#include "appcore/CoreProcessCleanupService.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QSet>
#include <QString>

#if defined(Q_OS_WIN)
#include <winsock2.h>
#include <ws2ipdef.h>
#include <windows.h>
#include <iphlpapi.h>
#include <tlhelp32.h>
#include <cwchar>
#include <vector>
#endif

#include "common/AppPaths.h"
#include "common/CorePidFile.h"
#include "common/LocalInboundPorts.h"

namespace {

#if defined(Q_OS_WIN)
bool isManagedCoreProcessName(const wchar_t* processName)
{
    static const wchar_t* kCoreProcessNames[] = {
        L"xray.exe",
        L"sing-box-client.exe",
        L"sing-box.exe",
        L"mihomo.exe",
        L"clash-meta.exe",
        L"tuic.exe",
    };

    if (processName == nullptr) {
        return false;
    }

    constexpr const wchar_t* kMihomoWindowsPrefix = L"mihomo-windows-";
    constexpr const wchar_t* kExeSuffix = L".exe";
    const size_t processNameLength = std::wcslen(processName);
    const size_t mihomoPrefixLength = std::wcslen(kMihomoWindowsPrefix);
    const size_t exeSuffixLength = std::wcslen(kExeSuffix);
    if (processNameLength > mihomoPrefixLength + exeSuffixLength
        && _wcsnicmp(processName, kMihomoWindowsPrefix, mihomoPrefixLength) == 0
        && _wcsicmp(processName + processNameLength - exeSuffixLength, kExeSuffix) == 0) {
        return true;
    }

    for (const wchar_t* targetName : kCoreProcessNames) {
        if (_wcsicmp(processName, targetName) == 0) {
            return true;
        }
    }
    return false;
}

QString processNameForPid(DWORD pid)
{
    HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snapshot == INVALID_HANDLE_VALUE) {
        return {};
    }

    PROCESSENTRY32W entry{};
    entry.dwSize = sizeof(entry);
    QString name;
    if (Process32FirstW(snapshot, &entry)) {
        do {
            if (entry.th32ProcessID == pid) {
                name = QString::fromWCharArray(entry.szExeFile);
                break;
            }
        } while (Process32NextW(snapshot, &entry));
    }
    CloseHandle(snapshot);
    return name;
}

QSet<DWORD> tcpListeningPidsForPorts(const QSet<quint16>& ports)
{
    QSet<DWORD> pids;
    if (ports.isEmpty()) {
        return pids;
    }

    ULONG tableSize = 0;
    DWORD result = GetExtendedTcpTable(
        nullptr,
        &tableSize,
        FALSE,
        AF_INET,
        TCP_TABLE_OWNER_PID_LISTENER,
        0);
    if (result != ERROR_INSUFFICIENT_BUFFER || tableSize == 0) {
        return pids;
    }

    std::vector<char> buffer(tableSize);
    auto* table = reinterpret_cast<PMIB_TCPTABLE_OWNER_PID>(buffer.data());
    result = GetExtendedTcpTable(
        table,
        &tableSize,
        FALSE,
        AF_INET,
        TCP_TABLE_OWNER_PID_LISTENER,
        0);
    if (result != NO_ERROR) {
        return pids;
    }

    for (DWORD index = 0; index < table->dwNumEntries; ++index) {
        const MIB_TCPROW_OWNER_PID& row = table->table[index];
        const quint16 port = ntohs(static_cast<u_short>(row.dwLocalPort));
        if (ports.contains(port) && row.dwOwningPid > 0) {
            pids.insert(row.dwOwningPid);
        }
    }

    return pids;
}

// A same-named core belonging to another client (v2rayN, Clash Verge, ...)
// listening on our configured port must not be killed: the name whitelist
// alone cannot tell it apart from our own orphan. Only processes whose
// executable lives under the application or configuration directory --
// where core updates install -- are ours to terminate. When the path
// cannot be read (elevated process), skip: missing an orphan leaves a port
// conflict the user can see, killing another app's core does not.
bool isManagedCorePath(HANDLE processHandle)
{
    wchar_t pathBuffer[32768];
    DWORD pathLength = static_cast<DWORD>(sizeof(pathBuffer) / sizeof(pathBuffer[0]));
    if (!QueryFullProcessImageNameW(processHandle, 0, pathBuffer, &pathLength)
        || pathLength == 0) {
        return false;
    }
    const QString executablePath = QDir::cleanPath(
        QString::fromWCharArray(pathBuffer, static_cast<int>(pathLength)));
    QStringList managedDirectories{AppPaths::applicationDirectory()};
    const QString configPath = AppPaths::resolvedConfigPath();
    if (!configPath.trimmed().isEmpty()) {
        managedDirectories.append(QFileInfo(configPath).dir().absolutePath());
    }
    for (const QString& directory : managedDirectories) {
        const QString prefix = QDir::cleanPath(directory) + QLatin1Char('/');
        if (executablePath.startsWith(prefix, Qt::CaseInsensitive)) {
            return true;
        }
    }
    return false;
}

QStringList terminateCorePids(const QSet<qint64>& pids)
{
    QStringList terminatedProcesses;
    for (qint64 pidValue : pids) {
        if (pidValue <= 0 || pidValue == QCoreApplication::applicationPid()) {
            continue;
        }

        const DWORD pid = static_cast<DWORD>(pidValue);
        const QString processName = processNameForPid(pid);
        if (processName.isEmpty()
            || !isManagedCoreProcessName(reinterpret_cast<const wchar_t*>(processName.utf16()))) {
            continue;
        }

        HANDLE processHandle = OpenProcess(PROCESS_TERMINATE | SYNCHRONIZE | PROCESS_QUERY_INFORMATION, FALSE, pid);
        if (processHandle == nullptr) {
            continue;
        }

        if (isManagedCorePath(processHandle) && TerminateProcess(processHandle, 1)) {
            WaitForSingleObject(processHandle, 1500);
            terminatedProcesses.append(QStringLiteral("%1(%2)").arg(processName).arg(pidValue));
        }
        CloseHandle(processHandle);
    }
    return terminatedProcesses;
}
#endif

} // namespace

QStringList CoreProcessCleanupService::cleanupOrphanCoreProcesses() const
{
#if defined(Q_OS_WIN)
    // This instance's pid file only (plus the legacy file for the default
    // instance): a sibling --config instance's recorded core is live, not
    // orphaned, and must survive this startup.
    const QSet<qint64> recordedPids = readCorePids();
    QStringList terminatedProcesses = terminateCorePids(recordedPids);
    writeCorePids(QSet<qint64>());
    return terminatedProcesses;
#else
    return {};
#endif
}

QStringList CoreProcessCleanupService::cleanupCoreProcessesUsingConfiguredPorts(const Config& config) const
{
#if defined(Q_OS_WIN)
    QSet<quint16> ports;
    const auto addPort = [&ports](int port) {
        if (port > 0 && port <= 65535) {
            ports.insert(static_cast<quint16>(port));
        }
    };
    addPort(config.localPort);
    addPort(LocalInboundPorts::httpPort(config));
    addPort(LocalInboundPorts::locationProbePort(config));

    QSet<qint64> pids;
    for (DWORD pid : tcpListeningPidsForPorts(ports)) {
        pids.insert(static_cast<qint64>(pid));
    }

    // A sibling instance (--config) running its core on a port this
    // instance also configured is not an orphan: its pid is recorded in
    // that instance's own pid file, and terminating it would take the
    // other installation offline to free a port that is legitimately in
    // use. The startup port check reports the conflict instead. This
    // instance's own recorded orphans stay in the set -- reaping those is
    // what this cleanup is for.
    pids.subtract(readOtherInstanceCorePids());

    return terminateCorePids(pids);
#else
    Q_UNUSED(config);
    return {};
#endif
}

std::optional<bool> CoreProcessCleanupService::isLoopbackTcpPortListening(quint16 port)
{
#if defined(Q_OS_WIN)
    // An empty answer is also what a failed table read returns; the readiness wait keeps a
    // periodic connect probe for exactly that case, so "not listed" never decides on its own.
    return !tcpListeningPidsForPorts(QSet<quint16>{port}).isEmpty();
#else
    Q_UNUSED(port);
    return std::nullopt;
#endif
}
