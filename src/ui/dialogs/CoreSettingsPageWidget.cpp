#include "ui/dialogs/CoreSettingsPageWidget.h"

#include <QCheckBox>
#include <QComboBox>
#include <QLabel>
#include <QProgressBar>
#include <QPushButton>
#include <QTabWidget>

#include "runtime/ProtocolCoreCompat.h"
#include "ui/dialogs/CoreSettingsPageSupport.h"

CoreSettingsPageWidget::CoreSettingsPageWidget(QWidget* parent)
    : QWidget(parent)
{
    setupUi();
}

void CoreSettingsPageWidget::setConfig(const Config& config)
{
    enableCacheFile4SboxCheck_->setChecked(config.dns().enableCacheFile4Sbox);
    {
        const QString muxProtocol = config.mux4SboxProtocol.trimmed();
        int muxProtocolIndex = mux4SboxProtocolCombo_->findData(muxProtocol);
        if (muxProtocolIndex < 0) {
            mux4SboxProtocolCombo_->addItem(muxProtocol, muxProtocol);
            muxProtocolIndex = mux4SboxProtocolCombo_->count() - 1;
        }
        mux4SboxProtocolCombo_->setCurrentIndex(muxProtocolIndex);
    }
    xrayEnableFragmentCheck_->setChecked(config.dns().enableFragment);
    {
        const QString userAgent = config.dns().defaultUserAgent.trimmed();
        const int userAgentIndex = xrayDefaultUserAgentCombo_->findData(userAgent);
        if (userAgentIndex >= 0) {
            xrayDefaultUserAgentCombo_->setCurrentIndex(userAgentIndex);
        } else {
            xrayDefaultUserAgentCombo_->setCurrentText(userAgent);
        }
    }
    tunEnableLegacyProtectCheck_->setChecked(config.tun().tunModeItem.enableLegacyProtect);
    coreTypeItems_ = config.policy().coreTypeItems;
    const CoreType preferredCore =
        CoreSettingsPageSupport::preferredCoreForItems(coreTypeItems_);
    const int preferredIndex =
        preferredCoreCombo_->findData(static_cast<int>(preferredCore));
    preferredCoreCombo_->setCurrentIndex(preferredIndex >= 0 ? preferredIndex : 0);
    // The programmatic selection above is not a user edit: until the
    // dropdown is actually changed, the stored matrix round-trips verbatim
    // (a mixed matrix shows as Automatic but is not rewritten to defaults).
    preferredCoreTouched_ = false;
    refreshCoreStatusPresentation();
}

void CoreSettingsPageWidget::setExistingCoreTypes(const QList<CoreType>& coreTypes)
{
    existingCoreTypes_.clear();
    for (const CoreType coreType : coreTypes) {
        const CoreType runtimeCore = resolveRuntimeCoreType(coreType);
        if (runtimeCore != CoreType::Unknown && !existingCoreTypes_.contains(runtimeCore)) {
            existingCoreTypes_.append(runtimeCore);
        }
    }
    refreshCoreStatusPresentation();
}

QList<CoreTypeItem> CoreSettingsPageWidget::collectCoreTypeItems() const
{
    if (!preferredCoreTouched_ || preferredCoreCombo_ == nullptr) {
        return coreTypeItems_;
    }
    const CoreType preferredCore =
        static_cast<CoreType>(preferredCoreCombo_->currentData().toInt());
    return CoreSettingsPageSupport::coreTypeItemsForPreferredCore(
        coreTypeItems_, preferredCore);
}

bool CoreSettingsPageWidget::enableCacheFile4Sbox() const
{
    return enableCacheFile4SboxCheck_ != nullptr && enableCacheFile4SboxCheck_->isChecked();
}

QString CoreSettingsPageWidget::mux4SboxProtocol() const
{
    return mux4SboxProtocolCombo_ == nullptr
        ? QString()
        : mux4SboxProtocolCombo_->currentData().toString().trimmed();
}

bool CoreSettingsPageWidget::xrayFragmentEnabled() const
{
    return xrayEnableFragmentCheck_ != nullptr && xrayEnableFragmentCheck_->isChecked();
}

QString CoreSettingsPageWidget::xrayDefaultUserAgent() const
{
    if (xrayDefaultUserAgentCombo_ == nullptr) {
        return QString();
    }
    const int index = xrayDefaultUserAgentCombo_->currentIndex();
    if (index >= 0
        && xrayDefaultUserAgentCombo_->currentText() == xrayDefaultUserAgentCombo_->itemText(index)) {
        return xrayDefaultUserAgentCombo_->itemData(index).toString().trimmed();
    }
    return xrayDefaultUserAgentCombo_->currentText().trimmed();
}

bool CoreSettingsPageWidget::legacyProtectEnabled() const
{
    return tunEnableLegacyProtectCheck_ != nullptr && tunEnableLegacyProtectCheck_->isChecked();
}

bool CoreSettingsPageWidget::validate(QString* errorMessage)
{
    Q_UNUSED(errorMessage);
    return true;
}

void CoreSettingsPageWidget::setCoreVersion(CoreType coreType, const QString& version)
{
    const int key = static_cast<int>(coreType);
    if (coreStatusRows_.contains(key)) {
        coreStatusRows_[key].versionText = version.trimmed();
        refreshCoreStatusPresentation();
    }
}

void CoreSettingsPageWidget::beginCoreUpdate(CoreType coreType)
{
    updatingCoreType_ = coreType;
    const int key = static_cast<int>(coreType);
    if (coreStatusRows_.contains(key)) {
        // A fresh run always starts the bar over from the first byte.
        auto& row = coreStatusRows_[key];
        row.downloadActive = true;
        row.downloadReceivedBytes = 0;
        row.downloadTotalBytes = 0;
        row.lastAttemptFailed = false;
        row.failureReason.clear();
        row.cancelRequested = false;
    }
    setCoreUpdateProgress(coreType, tr("Checking..."));
}

void CoreSettingsPageWidget::markCoreUpdateCancelRequested(CoreType coreType)
{
    const int key = static_cast<int>(coreType);
    if (coreStatusRows_.contains(key)) {
        coreStatusRows_[key].cancelRequested = true;
        refreshCoreStatusPresentation();
    }
}

void CoreSettingsPageWidget::setCoreUpdateProgress(CoreType coreType, const QString& message)
{
    const int key = static_cast<int>(coreType);
    if (coreStatusRows_.contains(key)) {
        coreStatusRows_[key].progressText = message.trimmed();
        refreshCoreStatusPresentation();
    }
}

void CoreSettingsPageWidget::setCoreUpdateDownloadProgress(CoreType coreType, qint64 bytesReceived, qint64 bytesTotal)
{
    const int key = static_cast<int>(coreType);
    if (coreStatusRows_.contains(key)) {
        auto& row = coreStatusRows_[key];
        row.downloadActive = true;
        row.downloadReceivedBytes = bytesReceived < 0 ? 0 : bytesReceived;
        row.downloadTotalBytes = bytesTotal < 0 ? 0 : bytesTotal;
        refreshCoreStatusPresentation();
    }
}

void CoreSettingsPageWidget::finishCoreUpdate(CoreType coreType, bool success, const QString& message)
{
    updatingCoreType_ = CoreType::Unknown;
    const int key = static_cast<int>(coreType);
    if (coreStatusRows_.contains(key)) {
        auto& row = coreStatusRows_[key];
        row.downloadActive = false;
        row.downloadReceivedBytes = 0;
        row.downloadTotalBytes = 0;
        row.cancelRequested = false;
        // The failure reason outlives the attempt: it becomes the retry button's
        // tooltip, which is where the user looks for it.
        row.lastAttemptFailed = !success;
        row.failureReason = success ? QString() : message.trimmed();
        row.progressText = success ? QString() : tr("Failed");
        refreshCoreStatusPresentation();
    }
}

void CoreSettingsPageWidget::setTunOptionsEnabled(bool enabled)
{
    tunEnableLegacyProtectCheck_->setEnabled(enabled);
    if (legacyProtectDisabledReason_ != nullptr) {
        legacyProtectDisabledReason_->setVisible(!enabled);
    }
}

void CoreSettingsPageWidget::setCoreDownloadHandler(const std::function<void(CoreType)>& handler)
{
    coreDownloadHandler_ = handler;
}

void CoreSettingsPageWidget::setCoreUpdateCancelHandler(const std::function<void(CoreType)>& handler)
{
    coreUpdateCancelHandler_ = handler;
}

void CoreSettingsPageWidget::refreshCoreStatusPresentation()
{
    for (auto it = coreStatusRows_.begin(); it != coreStatusRows_.end(); ++it) {
        const int key = it.key();
        const CoreType coreType = static_cast<CoreType>(key);
        auto& row = it.value();
        const CoreSettingsPageSupport::CoreStatusPresentation presentation =
            CoreSettingsPageSupport::coreStatusPresentation(CoreSettingsPageSupport::CoreStatusInput{
                coreType,
                updatingCoreType_,
                existingCoreTypes_,
                row.versionText,
                row.progressText,
                row.downloadReceivedBytes,
                row.downloadTotalBytes,
                row.downloadActive,
                row.lastAttemptFailed,
                row.failureReason,
                row.cancelRequested});

        if (row.versionLabel != nullptr) {
            row.versionLabel->setText(presentation.versionText);
            // While the bar is shown it stands in for the version line so the row does not grow
            // mid-download.
            row.versionLabel->setVisible(!presentation.downloadProgressVisible);
        }
        if (row.downloadProgress != nullptr) {
            row.downloadProgress->setVisible(presentation.downloadProgressVisible);
            row.downloadProgress->setToolTip(presentation.downloadProgressToolTip);
            if (presentation.downloadProgressVisible) {
                if (presentation.downloadIndeterminate) {
                    // Range 0/0 makes QProgressBar draw the busy indicator; the percent text is
                    // suppressed by Qt in that state.
                    row.downloadProgress->setRange(0, 0);
                } else {
                    row.downloadProgress->setRange(0, 100);
                    row.downloadProgress->setValue(presentation.downloadPercent);
                }
            } else {
                row.downloadProgress->setRange(0, 100);
                row.downloadProgress->setValue(0);
            }
        }
        if (row.statusLabel != nullptr) {
            row.statusLabel->setText(presentation.statusText);
            row.statusLabel->setVisible(presentation.statusVisible);
        }
        if (row.downloadButton != nullptr) {
            row.downloadButton->setText(presentation.downloadButtonText);
            row.downloadButton->setVisible(presentation.downloadButtonVisible);
            row.downloadButton->setEnabled(presentation.downloadButtonEnabled);
            row.downloadButton->setToolTip(presentation.downloadButtonToolTip);
        }
        if (row.cancelButton != nullptr) {
            row.cancelButton->setVisible(presentation.cancelButtonVisible);
            row.cancelButton->setEnabled(presentation.cancelButtonEnabled);
        }
    }
}
