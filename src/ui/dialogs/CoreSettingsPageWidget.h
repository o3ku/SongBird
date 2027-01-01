#pragma once

#include <functional>

#include <QList>
#include <QMap>
#include <QString>
#include <QWidget>

#include "domain/models/Config.h"
#include "domain/models/CoreTypeItem.h"

class QCheckBox;
class QComboBox;
class QLabel;
class QProgressBar;
class QPushButton;
class SettingsAdvancedSection;
class QTabWidget;

// Core page, simplified for first-time users: one Preferred core dropdown
// (Automatic / sing-box / Mihomo / Xray) instead of the per-protocol
// matrix, the per-core install/update tabs, and a collapsed Advanced
// section for the long-tail per-core options. The stored coreTypeItems
// matrix is preserved verbatim unless the user changes the dropdown, so a
// mixed matrix written by an older version survives untouched.
class CoreSettingsPageWidget final : public QWidget
{
    Q_OBJECT

public:
    explicit CoreSettingsPageWidget(QWidget* parent = nullptr);

    void setConfig(const Config& config);
    void setExistingCoreTypes(const QList<CoreType>& coreTypes);
    QList<CoreTypeItem> collectCoreTypeItems() const;
    bool enableCacheFile4Sbox() const;
    QString mux4SboxProtocol() const;
    bool xrayFragmentEnabled() const;
    QString xrayDefaultUserAgent() const;
    bool legacyProtectEnabled() const;
    bool validate(QString* errorMessage);
    void setCoreVersion(CoreType coreType, const QString& version);
    void beginCoreUpdate(CoreType coreType);
    void setCoreUpdateProgress(CoreType coreType, const QString& message);
    void setCoreUpdateDownloadProgress(CoreType coreType, qint64 bytesReceived, qint64 bytesTotal);
    void finishCoreUpdate(CoreType coreType, bool success, const QString& message = {});
    // Marks a cancellation as in flight so the cancel button greys out until the
    // worker actually stops.
    void markCoreUpdateCancelRequested(CoreType coreType);
    void setTunOptionsEnabled(bool enabled);
    void setCoreDownloadHandler(const std::function<void(CoreType)>& handler);
    // Invoked when the user presses Cancel during an update.
    void setCoreUpdateCancelHandler(const std::function<void(CoreType)>& handler);

private:
    struct CoreStatusRow {
        QLabel* versionLabel = nullptr;
        QLabel* statusLabel = nullptr;
        QProgressBar* downloadProgress = nullptr;
        QPushButton* downloadButton = nullptr;
        QPushButton* cancelButton = nullptr;
        QWidget* page = nullptr;
        QString versionText;
        QString progressText;
        qint64 downloadReceivedBytes = 0;
        qint64 downloadTotalBytes = 0;
        bool downloadActive = false;
        // The reason the last attempt failed, shown on the retry button's tooltip.
        bool lastAttemptFailed = false;
        QString failureReason;
        // A cancel was requested and the worker has not stopped yet.
        bool cancelRequested = false;
    };

    void setupUi();
    void refreshCoreStatusPresentation();

    QComboBox* preferredCoreCombo_ = nullptr;
    QCheckBox* enableCacheFile4SboxCheck_ = nullptr;
    QComboBox* mux4SboxProtocolCombo_ = nullptr;
    QCheckBox* xrayEnableFragmentCheck_ = nullptr;
    QComboBox* xrayDefaultUserAgentCombo_ = nullptr;
    QCheckBox* tunEnableLegacyProtectCheck_ = nullptr;
    QLabel* legacyProtectDisabledReason_ = nullptr;
    SettingsAdvancedSection* advancedSection_ = nullptr;
    QList<CoreTypeItem> coreTypeItems_;
    // True only after the user changes the Preferred core dropdown; while
    // false, collectCoreTypeItems() returns the stored matrix verbatim.
    bool preferredCoreTouched_ = false;
    QList<CoreType> existingCoreTypes_;
    QTabWidget* coreDetailTabs_ = nullptr;
    QMap<int, CoreStatusRow> coreStatusRows_;
    CoreType updatingCoreType_ = CoreType::Unknown;
    std::function<void(CoreType)> coreDownloadHandler_;
    std::function<void(CoreType)> coreUpdateCancelHandler_;
};
