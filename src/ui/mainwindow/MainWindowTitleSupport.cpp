#include "ui/mainwindow/MainWindowTitleSupport.h"

#include <QFontMetrics>
#include <QObject>

#include "common/TextElision.h"

QString MainWindowTitleSupport::formatWindowTitle(
    const QString& coreName,
    const QString& serverName,
    ProxyUiState proxyUiState,
    bool exitUnverified,
    bool tunEnabled,
    const QFontMetrics& fontMetrics,
    int serverNameMaximumWidth)
{
    const QString displayedCoreName = coreName.trimmed().isEmpty()
        ? QObject::tr("Unknown")
        : coreName.trimmed();
    const QString displayedServerName = serverName.trimmed().isEmpty()
        ? QObject::tr("None")
        : TextElision::elideRight(fontMetrics, serverName.trimmed(), serverNameMaximumWidth);
    // A waived outbound check means the exit was never verified; plain "Proxy ON" would
    // claim otherwise. The qualifier only ever rides the Active text -- the flag can
    // outlive the session, and a stopped proxy is just off.
    const QString proxyState = proxyUiState == ProxyUiState::Active
        ? (exitUnverified ? QObject::tr("Proxy ON (exit unverified)") : QObject::tr("Proxy ON"))
        : QObject::tr("Proxy OFF");
    const QString tunState = tunEnabled ? QObject::tr("TUN ON") : QObject::tr("TUN OFF");

    return QObject::tr("SongBird [%1] [%2] [%3] [%4]")
        .arg(displayedCoreName, displayedServerName, proxyState, tunState);
}
