#include "platform/windows/WindowsAutoRunService.h"

#include <QCoreApplication>
#include <QDir>
#include <QSettings>

#include "common/AppPaths.h"

namespace {

// The Run key launches with an arbitrary working directory, so the command
// pins the configuration file this process resolved with an explicit
// --config. Without it, a working-directory or --config setup silently
// landed on the executable-directory config at every logon.
QString autoRunCommand()
{
    QString command = QStringLiteral("\"%1\"")
        .arg(QDir::toNativeSeparators(QCoreApplication::applicationFilePath()));
    const QString configPath = AppPaths::resolvedConfigPath();
    if (!configPath.trimmed().isEmpty()) {
        command += QStringLiteral(" --config \"%1\"")
            .arg(QDir::toNativeSeparators(configPath));
    }
    return command;
}

} // namespace

bool WindowsAutoRunService::isEnabled() const
{
    QSettings settings(QString::fromUtf8(AutoRunRegistryPath), QSettings::NativeFormat);
    const QString current = settings.value(QString::fromUtf8(AutoRunValueName)).toString().trimmed();
    const QString exePath = QDir::toNativeSeparators(QCoreApplication::applicationFilePath());
    // Accept the current command, the previous bare-executable command, and
    // the unquoted form, so an entry written by an older build still reads
    // as enabled instead of flipping the setting off in the UI.
    return current.compare(autoRunCommand(), Qt::CaseInsensitive) == 0
        || current.compare(QStringLiteral("\"%1\"").arg(exePath), Qt::CaseInsensitive) == 0
        || current.compare(exePath, Qt::CaseInsensitive) == 0;
}

bool WindowsAutoRunService::setEnabled(bool enabled) const
{
    QSettings settings(QString::fromUtf8(AutoRunRegistryPath), QSettings::NativeFormat);
    if (enabled) {
        settings.setValue(QString::fromUtf8(AutoRunValueName), autoRunCommand());
    } else {
        settings.remove(QString::fromUtf8(AutoRunValueName));
    }

    settings.sync();
    return settings.status() == QSettings::NoError;
}
