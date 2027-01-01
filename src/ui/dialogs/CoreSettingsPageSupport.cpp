#include "ui/dialogs/CoreSettingsPageSupport.h"

#include <QCoreApplication>

#include "runtime/ProtocolCoreCompat.h"

namespace {

QString trCoreSettings(const char* text)
{
    return QCoreApplication::translate("CoreSettingsPageWidget", text);
}

// Human-readable byte count for a tooltip. Kept here rather than in Qt's
// QLocale because the unit symbols are the same in every locale this app ships,
// and this way the numbers line up with what the download reports.
QString formatByteCount(qint64 bytes)
{
    constexpr double kKilo = 1024.0;
    constexpr double kMega = kKilo * 1024.0;
    constexpr double kGiga = kMega * 1024.0;

    const double value = static_cast<double>(qMax<qint64>(0, bytes));
    if (value >= kGiga) {
        return QStringLiteral("%1 GB").arg(value / kGiga, 0, 'f', 2);
    }
    if (value >= kMega) {
        return QStringLiteral("%1 MB").arg(value / kMega, 0, 'f', 1);
    }
    if (value >= kKilo) {
        return QStringLiteral("%1 KB").arg(value / kKilo, 0, 'f', 1);
    }
    return QStringLiteral("%1 B").arg(static_cast<qint64>(value));
}

} // namespace

QStringList CoreSettingsPageSupport::singBoxMuxProtocolOptions()
{
    return {
        QStringLiteral("h2mux"),
        QStringLiteral("smux"),
        QStringLiteral("yamux"),
        QString()};
}

QStringList CoreSettingsPageSupport::xrayUserAgentOptions()
{
    return {
        QString(),
        QStringLiteral("chrome"),
        QStringLiteral("firefox"),
        QStringLiteral("edge"),
        QStringLiteral("golang")};
}

namespace {

// Effective core for one protocol under a stored matrix: the stored value
// when it can run the protocol, the default otherwise -- the same reading
// configuredCoreTypeForProtocol() applies at runtime.
CoreType effectiveCoreForProtocol(const QList<CoreTypeItem>& items, ConfigType configType)
{
    for (const CoreTypeItem& item : items) {
        if (item.configType != static_cast<int>(configType)) {
            continue;
        }
        const CoreType stored = resolveRuntimeCoreType(static_cast<CoreType>(item.coreType));
        if (stored != CoreType::Unknown && protocolSupportsCore(configType, stored)) {
            return stored;
        }
        break;
    }
    return defaultCoreTypeForProtocol(configType);
}

CoreType unifiedCoreForProtocol(CoreType preferredCore, ConfigType configType)
{
    if (preferredCore != CoreType::Unknown && protocolSupportsCore(configType, preferredCore)) {
        return preferredCore;
    }
    return defaultCoreTypeForProtocol(configType);
}

bool itemsMatchPreferredCore(const QList<CoreTypeItem>& items, CoreType preferredCore)
{
    for (const ConfigType configType : configurableCoreProtocols()) {
        if (effectiveCoreForProtocol(items, configType)
            != unifiedCoreForProtocol(preferredCore, configType)) {
            return false;
        }
    }
    return true;
}

} // namespace

CoreType CoreSettingsPageSupport::preferredCoreForItems(const QList<CoreTypeItem>& coreTypeItems)
{
    // Automatic wins ties: an empty or default matrix is what a fresh
    // install carries, and it must not read as a deliberate single-core pick.
    if (itemsMatchPreferredCore(coreTypeItems, CoreType::Unknown)) {
        return CoreType::Unknown;
    }
    for (const CoreType core : orderedCoreTypes()) {
        if (itemsMatchPreferredCore(coreTypeItems, core)) {
            return core;
        }
    }
    return CoreType::Unknown;
}

QList<CoreTypeItem> CoreSettingsPageSupport::coreTypeItemsForPreferredCore(
    const QList<CoreTypeItem>& storedItems,
    CoreType preferredCore)
{
    QList<CoreTypeItem> items = storedItems;
    for (const ConfigType configType : configurableCoreProtocols()) {
        const CoreTypeItem unified{
            static_cast<int>(configType),
            static_cast<int>(unifiedCoreForProtocol(preferredCore, configType))};
        bool replaced = false;
        for (CoreTypeItem& item : items) {
            if (item.configType == unified.configType) {
                item = unified;
                replaced = true;
                break;
            }
        }
        if (!replaced) {
            items.append(unified);
        }
    }
    return items;
}

QString CoreSettingsPageSupport::coreStatusTextForProgress(const QString& message)
{
    const QString trimmedMessage = message.trimmed();
    if (trimmedMessage.isEmpty()) {
        return QString();
    }

    const QString lowerMessage = trimmedMessage.toLower();
    if (lowerMessage == trCoreSettings("Failed").toLower()) {
        return trCoreSettings("Failed");
    }
    if (lowerMessage.contains(QStringLiteral("download"))
        || lowerMessage.contains(QStringLiteral("extract"))
        || lowerMessage.contains(QStringLiteral("install"))
        || lowerMessage.contains(QStringLiteral("preparing"))) {
        return trCoreSettings("Downloading...");
    }
    if (lowerMessage.contains(QStringLiteral("checking"))
        || lowerMessage.contains(QStringLiteral("selected"))
        || lowerMessage.contains(QStringLiteral("current"))
        || lowerMessage.contains(QStringLiteral("latest"))
        || lowerMessage.contains(QStringLiteral("release metadata"))) {
        return trCoreSettings("Checking...");
    }

    return trCoreSettings("Checking...");
}

CoreSettingsPageSupport::CoreStatusPresentation CoreSettingsPageSupport::coreStatusPresentation(
    const CoreStatusInput& input)
{
    const bool updateRunning = input.updatingCoreType != CoreType::Unknown;
    const bool isActive = input.coreType == input.updatingCoreType;
    const bool installed = input.existingCoreTypes.contains(input.coreType);

    CoreStatusPresentation presentation;
    if (isActive) {
        presentation.versionText = trCoreSettings("Downloading...");
    } else if (!input.versionText.isEmpty()) {
        presentation.versionText = input.versionText;
    } else if (installed) {
        presentation.versionText = trCoreSettings("Installed");
    } else {
        presentation.versionText = trCoreSettings("Not found");
    }

    presentation.statusText = coreStatusTextForProgress(input.progressText);
    presentation.statusVisible = !isActive && !presentation.statusText.isEmpty();
    presentation.downloadButtonText = installed ? trCoreSettings("Update") : trCoreSettings("Install");
    presentation.downloadButtonVisible = !isActive;
    presentation.downloadButtonEnabled = !updateRunning;

    // Cancel is only meaningful while this core is the one being updated and the
    // worker has not already been asked to stop.
    presentation.cancelButtonVisible = isActive;
    presentation.cancelButtonEnabled = isActive && !input.cancelRequested;

    // The button is a retry after a failure, and its tooltip carries the reason so the
    // user does not have to open the log to find out what went wrong.
    if (!isActive && input.lastAttemptFailed) {
        presentation.downloadButtonText = trCoreSettings("Retry");
        const QString reason = input.failureReason.trimmed();
        presentation.downloadButtonToolTip = reason.isEmpty()
            ? trCoreSettings("The last attempt failed. Select to try again.")
            : trCoreSettings("The last attempt failed: %1").arg(reason);
    } else if (!isActive && !presentation.downloadButtonEnabled) {
        presentation.downloadButtonToolTip = trCoreSettings("Another core is being updated.");
    }

    if (input.downloadActive && isActive) {
        if (input.downloadTotalBytes > 0) {
            presentation.downloadPercent = qBound(
                0,
                static_cast<int>((input.downloadReceivedBytes * 100) / input.downloadTotalBytes),
                100);
            presentation.downloadIndeterminate = false;
        } else {
            // Content length unknown: the bar runs as a busy indicator instead of showing a
            // bogus percentage.
            presentation.downloadPercent = 0;
            presentation.downloadIndeterminate = true;
        }
        presentation.downloadProgressVisible = true;

        // The bar is only wide enough for the percentage, so the byte counts go in the
        // tooltip -- which is also the only place the user can see how big the download is.
        if (input.downloadTotalBytes > 0) {
            presentation.downloadProgressToolTip = trCoreSettings("%1 of %2 downloaded (%3%)")
                .arg(formatByteCount(input.downloadReceivedBytes),
                     formatByteCount(input.downloadTotalBytes))
                .arg(presentation.downloadPercent);
        } else {
            presentation.downloadProgressToolTip = trCoreSettings("%1 downloaded")
                .arg(formatByteCount(input.downloadReceivedBytes));
        }
    }
    return presentation;
}
