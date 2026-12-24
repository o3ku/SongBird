#include "ui/mainwindow/StatusBarSupport.h"

#include <QCoreApplication>
#include <QFontMetrics>
#include <QObject>
#include <QStringList>

namespace {

struct CoreSelection {
    QString nodeName;
    QString groupName;
};

// The composition root formats the core's pick as "Group node: X" once a
// node is known and "Group: Y" before that. Both spellings are translated
// under the AppBootstrap context, so the prefixes are re-derived through the
// same translation instead of matching one language's literal.
CoreSelection parseCoreSelectedNodeText(const QString& text)
{
    const QString trimmed = text.trimmed();
    if (trimmed.isEmpty()) {
        return {};
    }

    const QString nodePrefix =
        QCoreApplication::translate("AppBootstrap", "Group node: %1").arg(QString());
    if (!nodePrefix.trimmed().isEmpty() && trimmed.startsWith(nodePrefix)) {
        return {trimmed.mid(nodePrefix.size()).trimmed(), QString()};
    }
    const QString groupPrefix =
        QCoreApplication::translate("AppBootstrap", "Group: %1").arg(QString());
    if (!groupPrefix.trimmed().isEmpty() && trimmed.startsWith(groupPrefix)) {
        return {QString(), trimmed.mid(groupPrefix.size()).trimmed()};
    }

    // An unrecognised spelling is treated as a bare node name: showing it is
    // better than dropping the one piece of group-mode state the user has.
    return {trimmed, QString()};
}

QString separator()
{
    return QStringLiteral(" \u00b7 ");
}

} // namespace

QString StatusBarSupport::elideTextWithThreeDots(
    const QFontMetrics& fontMetrics,
    const QString& text,
    int availableWidth)
{
    static const QString ellipsis = QStringLiteral("...");
    if (availableWidth <= 0 || fontMetrics.horizontalAdvance(text) <= availableWidth) {
        return text;
    }

    if (fontMetrics.horizontalAdvance(ellipsis) >= availableWidth) {
        return ellipsis;
    }

    int low = 0;
    int high = text.size();
    while (low < high) {
        const int mid = (low + high + 1) / 2;
        const QString candidate = text.left(mid) + ellipsis;
        if (fontMetrics.horizontalAdvance(candidate) <= availableWidth) {
            low = mid;
        } else {
            high = mid - 1;
        }
    }

    return text.left(low) + ellipsis;
}

StatusBarSupport::EffectiveStatus StatusBarSupport::effectiveStatus(const EffectiveStatusInput& input)
{
    const CoreSelection coreSelection = parseCoreSelectedNodeText(input.coreSelectedNodeText);
    const QString currentName = input.currentServerName.trimmed();
    const bool running = input.proxyUiState == ProxyUiState::Active
        || input.proxyUiState == ProxyUiState::Transitioning;
    // The system proxy is expected to be applied while a session is active
    // unless TUN is carrying the traffic instead. Active-but-not-applied is
    // the abnormal case the segment must call out, not silently imply.
    const bool systemProxyAbnormal = input.proxyUiState == ProxyUiState::Active
        && input.systemProxyExpected
        && !input.systemProxyApplied
        && !input.tunEnabled;

    QString base;
    QString nodeName;
    if (!input.hasServers) {
        base = QObject::tr("No servers - import a subscription or add a server");
    } else if (input.groupAutoSwitch) {
        QString groupLabel = input.groupLabel.trimmed();
        if (groupLabel.isEmpty()) {
            groupLabel = coreSelection.groupName;
        }
        if (groupLabel.isEmpty()) {
            groupLabel = QObject::tr("Location");
        }
        nodeName = coreSelection.nodeName;
        // While stopped there is no core pick to point at yet.
        base = input.proxyUiState == ProxyUiState::Idle
            ? QObject::tr("%1 group \u00b7 Auto-switch").arg(groupLabel)
            : QObject::tr("%1 group \u00b7 Auto-switch \u2192 %2")
                  .arg(groupLabel, nodeName.isEmpty() ? QObject::tr("selecting...") : nodeName);
    } else if (currentName.isEmpty()) {
        base = QObject::tr("No server selected - pick a node, then START");
    } else {
        nodeName = currentName;
        base = QObject::tr("Fixed: %1").arg(currentName);
    }

    if (input.tunEnabled && running) {
        base += separator() + QStringLiteral("TUN");
    }
    if (systemProxyAbnormal) {
        base += separator() + QObject::tr("System proxy off");
    }

    QString text = base;
    QString semanticState = QStringLiteral("neutral");
    switch (input.proxyUiState) {
    case ProxyUiState::Active:
        semanticState = systemProxyAbnormal ? QStringLiteral("error") : QStringLiteral("success");
        break;
    case ProxyUiState::Transitioning:
        text = QObject::tr("Starting...") + separator() + base;
        break;
    case ProxyUiState::Inconsistent:
        text = QObject::tr("Proxy error") + separator() + base;
        semanticState = QStringLiteral("error");
        break;
    case ProxyUiState::Idle:
        if (input.hasServers && (!currentName.isEmpty() || input.groupAutoSwitch)) {
            text = base + separator() + QObject::tr("Stopped");
        }
        break;
    }
    if (semanticState == QStringLiteral("neutral") && !input.warningText.trimmed().isEmpty()) {
        semanticState = QStringLiteral("warning");
    }

    QStringList toolTipLines;
    toolTipLines.append(text);
    if (!nodeName.isEmpty()) {
        toolTipLines.append(QObject::tr("Node: %1").arg(nodeName));
    }
    if (!input.currentServerLocation.trimmed().isEmpty()) {
        toolTipLines.append(QObject::tr("Location: %1").arg(input.currentServerLocation.trimmed()));
    }
    if (!input.listenSummary.trimmed().isEmpty()) {
        toolTipLines.append(QObject::tr("Listening: %1").arg(input.listenSummary.trimmed()));
    }
    if (!input.coreName.trimmed().isEmpty()) {
        toolTipLines.append(QObject::tr("Core: %1").arg(input.coreName.trimmed()));
    }
    toolTipLines.append(QObject::tr("System proxy: %1")
        .arg(input.systemProxyApplied ? QObject::tr("On") : QObject::tr("Off")));
    if (input.tunEnabled) {
        toolTipLines.append(QObject::tr("TUN: %1").arg(QObject::tr("On")));
    }
    if (!input.warningText.trimmed().isEmpty()) {
        toolTipLines.append(input.warningText.trimmed());
    }
    toolTipLines.append(QObject::tr("Click to show the current server."));

    return {text, toolTipLines.join(QLatin1Char('\n')), semanticState};
}

QString StatusBarSupport::backgroundTaskStatusText(
    bool backgroundTaskRunning,
    const QString& backgroundTaskDescription,
    const QString& updateAvailableText)
{
    if (backgroundTaskRunning && !backgroundTaskDescription.trimmed().isEmpty()) {
        return QObject::tr("Task: %1").arg(backgroundTaskDescription.trimmed());
    }

    return updateAvailableText.trimmed();
}
