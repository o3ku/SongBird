#pragma once

#include <QDateTime>
#include <QDialog>
#include <QLineEdit>
#include <QList>

#include "domain/models/Config.h"

class QCheckBox;
class QCloseEvent;
class QDialogButtonBox;
class QLabel;
class QStackedLayout;
class QTabBar;
class QPushButton;
class QShowEvent;
class QWidget;
class CoreSettingsPageWidget;
class DnsSettingsPageWidget;
class GeneralSettingsPageWidget;
class RoutingSettingsPageWidget;
class SubscriptionSettingsPageWidget;
class TunSettingsPageWidget;

class SettingsDialog final : public QDialog {
    Q_OBJECT

public:
    explicit SettingsDialog(QWidget* parent = nullptr);

    void setConfig(const Config& config);
    Config config() const;
    bool wasRestoreBackupRequested() const { return restoreBackupRequested_; }
    bool wasUpdateSubRequested() const { return updateSubRequested_; }
    bool wasCoreDownloadRequested() const { return coreDownloadRequested_; }
    CoreType requestedCoreDownload() const { return requestedCoreDownload_; }
    QList<int> selectedSubRows() const;
    QStringList selectedSubIds() const;
    void selectTab(int index) { requestedTabIndex_ = index; }
    void setExistingCoreTypes(const QList<CoreType>& coreTypes);
    void setCoreVersion(CoreType coreType, const QString& version);
    void beginCoreUpdate(CoreType coreType);
    void setCoreUpdateProgress(CoreType coreType, const QString& message);
    void setCoreUpdateDownloadProgress(CoreType coreType, qint64 bytesReceived, qint64 bytesTotal);
    void markCoreUpdateCancelRequested(CoreType coreType);
    void finishCoreUpdate(CoreType coreType, bool success, const QString& message = {});
    void setBackupInfo(const QString& directoryPath, const QDateTime& latestBackup);
    void showBackupResult(const QString& message);

signals:
    void coreDownloadRequested(int coreTypeValue);
    void backupNowRequested();
    void coreUpdateCancelRequested(int coreTypeValue);

protected:
    void showEvent(QShowEvent* event) override;
    void closeEvent(QCloseEvent* event) override;
    void reject() override;

private:
    void setupUi();
    int coreSettingsTabIndex() const;
    // OK gate: first invalid page is shown, marked and focused; false keeps
    // the dialog open.
    bool validatePages();
    void wireDirtyTracking();
    void markDirty();
    void updateDirtyPresentation();
    bool confirmDiscardEdits(const QString& actionText);
    void requestRestoreBackup();
    void clampToAvailableGeometry();

    QLabel* dirtyStatusLabel_ = nullptr;
    bool dirty_ = false;
    bool suppressDirty_ = false;
    // Stack index per page widget, for switching to the page that failed
    // validation (the stack holds scroll-area wrappers, not the pages).
    QList<QWidget*> settingsPages_;

    Config config_;
    GeneralSettingsPageWidget* generalSettingsPage_ = nullptr;
    TunSettingsPageWidget* tunSettingsPage_ = nullptr;
    QPushButton* backupNowButton_ = nullptr;
    QPushButton* restoreBackupButton_ = nullptr;
    QDialogButtonBox* buttonBox_ = nullptr;
    bool restoreBackupRequested_ = false;
    bool updateSubRequested_ = false;
    // Captured by the Update button, not read when the dialog closes: the list can be reordered in
    // between, and the rows that were selected would then name other subscriptions.
    QStringList updateSubRequestedIds_;
    bool coreDownloadRequested_ = false;
    CoreType requestedCoreDownload_ = CoreType::Unknown;
    QTabBar* settingsTabBar_ = nullptr;
    QStackedLayout* settingsStackLayout_ = nullptr;
    int requestedTabIndex_ = 0;

    SubscriptionSettingsPageWidget* subscriptionSettingsPage_ = nullptr;
    RoutingSettingsPageWidget* routingSettingsPage_ = nullptr;
    CoreSettingsPageWidget* coreSettingsPage_ = nullptr;
    DnsSettingsPageWidget* dnsSettingsPage_ = nullptr;
};
