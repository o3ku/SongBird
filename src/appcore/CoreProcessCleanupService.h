#pragma once

#include <optional>

#include <QStringList>
#include <QtGlobal>

#include "domain/models/Config.h"

class CoreProcessCleanupService
{
public:
    QStringList cleanupOrphanCoreProcesses() const;
    // The ports come from LocalInboundPorts, not from a caller-supplied offset: a second way to
    // spell the probe port is exactly what let the applied proxy port and the bound port diverge.
    QStringList cleanupCoreProcessesUsingConfiguredPorts(const Config& config) const;
    // Whether the OS listener table shows a TCP LISTEN socket on `port` (IPv4). nullopt where no
    // table is available (every platform but Windows). Safe to call from a worker thread; the
    // startup readiness wait (CoreListenReadiness) polls it instead of opening sockets.
    static std::optional<bool> isLoopbackTcpPortListening(quint16 port);
};
