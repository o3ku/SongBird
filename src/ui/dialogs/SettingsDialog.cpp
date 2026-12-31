#include "ui/dialogs/SettingsDialog.h"
#include "common/DialogUtils.h"

#include <QAbstractItemView>
#include <QAction>
#include <QCheckBox>
#include <QCloseEvent>
#include <QColor>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QFrame>
#include <QGuiApplication>
#include <QLabel>
#include <QLineEdit>
#include <QListView>
#include <QMessageBox>
#include <QPalette>
#include <QPushButton>
#include <QFontMetrics>
#include <QScreen>
#include <QScrollArea>
#include <QShowEvent>
#include <QSizePolicy>
#include <QSpinBox>
#include <QStackedLayout>
#include <QTabBar>
#include <QTableWidget>
#include <QTextEdit>
#include <QVBoxLayout>

#include <QWidget>

#include "domain/models/RoutingProfiles.h"
#include "ui/dialogs/CoreSettingsPageWidget.h"
#include "ui/dialogs/DnsSettingsPageWidget.h"
#include "ui/dialogs/GeneralSettingsPageWidget.h"
#include "ui/dialogs/RoutingSettingsPageWidget.h"
#include "ui/dialogs/SubscriptionSettingsPageWidget.h"
#include "ui/dialogs/TunSettingsPageWidget.h"
#include "ui/theme/AppTheme.h"
#include "runtime/ProtocolCoreCompat.h"

namespace {

class SettingsTabBar final : public QTabBar
{
public:
    explicit SettingsTabBar(QWidget* parent = nullptr)
        : QTabBar(parent)
    {
    }

    QSize tabSizeHint(int index) const override
    {
        QSize hint = QTabBar::tabSizeHint(index);
        constexpr int boldTextSafetyPadding = 8;

        QFont baseFont = font();
        QFont boldFont = baseFont;
        boldFont.setWeight(QFont::DemiBold);

        const QString label = tabText(index);
        const int baseWidth = QFontMetrics(baseFont).horizontalAdvance(label);
        const int boldWidth = QFontMetrics(boldFont).horizontalAdvance(label);
        hint.rwidth() += qMax(0, boldWidth - baseWidth) + boldTextSafetyPadding;

        return hint;
    }
};

QList<CoreTypeItem> mergeCoreTypeItems(
    const QList<CoreTypeItem>& previousItems,
    const QList<CoreTypeItem>& visibleItems)
{
    QList<CoreTypeItem> merged = previousItems.isEmpty() ? defaultCoreTypeItems() : previousItems;

    for (const CoreTypeItem& visibleItem : visibleItems) {
        bool replaced = false;
        for (CoreTypeItem& item : merged) {
            if (item.configType == visibleItem.configType) {
                item = visibleItem;
                replaced = true;
                break;
            }
        }
        if (!replaced) {
            merged.append(visibleItem);
        }
    }

    return merged;
}

} // namespace

SettingsDialog::SettingsDialog(QWidget* parent)
    : QDialog(parent)
{
    // Narrow enough for a half-screen snap or a small display: every page
    // sits in a scroll area, so 420 stays usable instead of clipping. The
    // cap keeps form rows from stretching across a wide monitor.
    setMinimumWidth(420);
    setMaximumWidth(960);
    setupUi();
}

void SettingsDialog::showEvent(QShowEvent* event)
{
    QDialog::showEvent(event);
    clampToAvailableGeometry();
}

void SettingsDialog::clampToAvailableGeometry()
{
    QScreen* screen = QGuiApplication::screenAt(frameGeometry().center());
    if (screen == nullptr) {
        screen = QGuiApplication::primaryScreen();
    }
    if (screen == nullptr) {
        return;
    }
    const QRect available = screen->availableGeometry();
    // Normal size is 800 wide, capped at the 960 maximum; on a smaller
    // display the dialog takes what there is (down to the 420 minimum) and
    // the per-page scroll areas absorb the rest. The frame decorations sit
    // outside width()/height(), so they come off the available area too.
    const QSize frameExtra = frameGeometry().size() - size();
    const int targetWidth = qMin(qMin(qMax(width(), 800), maximumWidth()),
        qMax(available.width() - frameExtra.width(), minimumWidth()));
    const int targetHeight = qMin(height(),
        qMax(available.height() - frameExtra.height(), minimumHeight()));
    if (targetWidth != this->width() || targetHeight != this->height()) {
        resize(targetWidth, targetHeight);
    }
    QRect frame = frameGeometry();
    frame.moveLeft(qBound(available.left(), frame.left(),
        qMax(available.left(), available.right() - frame.width() + 1)));
    frame.moveTop(qBound(available.top(), frame.top(),
        qMax(available.top(), available.bottom() - frame.height() + 1)));
    move(frame.topLeft());
}

void SettingsDialog::setConfig(const Config& config)
{
    suppressDirty_ = true;
    config_ = config;

    if (generalSettingsPage_ != nullptr) {
        generalSettingsPage_->setConfig(config);
    }
    if (routingSettingsPage_ != nullptr) {
        routingSettingsPage_->setConfig(config);
    }

    if (subscriptionSettingsPage_ != nullptr) {
        subscriptionSettingsPage_->setSubscriptions(config.collection().subscriptions);
        subscriptionSettingsPage_->setAutoUpdate(
            config.subscriptionAutoUpdateEnabled, config.subscriptionAutoUpdateIntervalHours);
    }

    if (coreSettingsPage_ != nullptr) {
        coreSettingsPage_->setConfig(config);
    }

    if (tunSettingsPage_ != nullptr) {
        tunSettingsPage_->setConfig(config);
    }

    if (dnsSettingsPage_ != nullptr) {
        dnsSettingsPage_->setConfig(config);
    }

    const int targetTabIndex = settingsTabBar_ == nullptr || settingsTabBar_->count() == 0
        ? 0
        : qBound(0, requestedTabIndex_, settingsTabBar_->count() - 1);
    if (settingsTabBar_ != nullptr) {
        settingsTabBar_->setCurrentIndex(targetTabIndex);
    }
    if (settingsStackLayout_ != nullptr) {
        settingsStackLayout_->setCurrentIndex(targetTabIndex);
    }
    requestedTabIndex_ = 0;
    if (coreSettingsPage_ != nullptr && tunSettingsPage_ != nullptr) {
        coreSettingsPage_->setTunOptionsEnabled(tunSettingsPage_->tunEnabled());
    }
    // Rows and route cards are rebuilt by the pages above, so their controls
    // are new widgets that dirty tracking has not seen yet.
    wireDirtyTracking();
    suppressDirty_ = false;
    dirty_ = false;
    updateDirtyPresentation();
}

void SettingsDialog::setExistingCoreTypes(const QList<CoreType>& coreTypes)
{
    // Called after setConfig by the runner; reloading the core table moves
    // combos programmatically and is not a user edit.
    const bool wasSuppressed = suppressDirty_;
    suppressDirty_ = true;
    if (coreSettingsPage_ != nullptr) {
        coreSettingsPage_->setExistingCoreTypes(coreTypes);
    }
    suppressDirty_ = wasSuppressed;
}

void SettingsDialog::setBackupInfo(const QString& directoryPath, const QDateTime& latestBackup)
{
    if (generalSettingsPage_ != nullptr) {
        generalSettingsPage_->setBackupInfo(directoryPath, latestBackup);
    }
}

void SettingsDialog::showBackupResult(const QString& message)
{
    // The bottom status label, not a page: Back Up Now lives in the action
    // bar and can be clicked from any tab, so its outcome has to be visible
    // from any tab too. The next edit's dirty presentation replaces it.
    if (dirtyStatusLabel_ != nullptr && !message.trimmed().isEmpty()) {
        dirtyStatusLabel_->setText(message);
        dirtyStatusLabel_->setToolTip(message);
    }
}

Config SettingsDialog::config() const
{
    Config updated = config_;
    if (generalSettingsPage_ != nullptr) {
        generalSettingsPage_->applyToConfig(updated);
    }
    if (routingSettingsPage_ != nullptr) {
        const QList<RoutingItem> routingItems = routingSettingsPage_->routingItems();
        updated.collection().routingModeId = RoutingProfiles::defaultRoutingModeId();
        for (const RoutingItem& item : routingItems) {
            if (item.locked && !item.id.trimmed().isEmpty()) {
                updated.collection().routingModeId = item.id;
                break;
            }
        }
        updated.collection().customRoutingItems = RoutingProfiles::customRoutingItemsFromRuntime(routingItems);
        updated.collection().routingCustomRules = routingSettingsPage_->routingCustomRules();
        RoutingProfiles::normalizeRoutingConfig(updated.collection());
        updated.ui().settingsRoutingRuleTabKey = routingSettingsPage_->settingsRoutingRuleTabKey();
    }
    if (subscriptionSettingsPage_ != nullptr) {
        updated.collection().subscriptions = subscriptionSettingsPage_->subscriptions();
        updated.subscriptionAutoUpdateEnabled = subscriptionSettingsPage_->autoUpdateEnabled();
        updated.subscriptionAutoUpdateIntervalHours = subscriptionSettingsPage_->autoUpdateIntervalHours();
    }
    if (coreSettingsPage_ != nullptr) {
        updated.dns().enableCacheFile4Sbox = coreSettingsPage_->enableCacheFile4Sbox();
        updated.mux4SboxProtocol = coreSettingsPage_->mux4SboxProtocol();
        updated.dns().enableFragment = coreSettingsPage_->xrayFragmentEnabled();
        updated.dns().defaultUserAgent = coreSettingsPage_->xrayDefaultUserAgent();
        // sing-box-only DNS options, now on the Core page.
        updated.dns().proxyServerDns = coreSettingsPage_->proxyServerDns();
        updated.dns().blockBindingQuery = coreSettingsPage_->blockBindingQuery();
        updated.dns().globalFakeIp = coreSettingsPage_->globalFakeIp();
        // Xray-only DNS options, now on the Core page.
        updated.dns().serveStale = coreSettingsPage_->serveStale();
        updated.dns().parallelQuery = coreSettingsPage_->parallelQuery();
        updated.dns().directExpectedIps = coreSettingsPage_->directExpectedIps();
        updated.policy().coreTypeItems = mergeCoreTypeItems(
            updated.policy().coreTypeItems,
            coreSettingsPage_->collectCoreTypeItems());
    }
    if (tunSettingsPage_ != nullptr) {
        tunSettingsPage_->applyToConfig(updated);
    }
    if (coreSettingsPage_ != nullptr) {
        updated.tun().tunModeItem.enableLegacyProtect = coreSettingsPage_->legacyProtectEnabled();
    }

    if (dnsSettingsPage_ != nullptr) {
        dnsSettingsPage_->applyToConfig(updated);
    }

    return updated;
}

void SettingsDialog::setupUi()
{
    setWindowTitle(tr("Settings"));
    resize(800, 560);
    AppTheme::applyCompactFont(this);

    generalSettingsPage_ = new GeneralSettingsPageWidget(this);
    subscriptionSettingsPage_ = new SubscriptionSettingsPageWidget(this);
    routingSettingsPage_ = new RoutingSettingsPageWidget(this);
    coreSettingsPage_ = new CoreSettingsPageWidget(this);
    coreSettingsPage_->setCoreDownloadHandler([this](CoreType core) {
        coreDownloadRequested_ = true;
        requestedCoreDownload_ = core;
        emit coreDownloadRequested(static_cast<int>(core));
    });
    coreSettingsPage_->setCoreUpdateCancelHandler([this](CoreType core) {
        emit coreUpdateCancelRequested(static_cast<int>(core));
    });
    tunSettingsPage_ = new TunSettingsPageWidget(this);
    dnsSettingsPage_ = new DnsSettingsPageWidget(this);

    settingsTabBar_ = new SettingsTabBar(this);
    settingsTabBar_->setObjectName(QStringLiteral("settingsTabBar"));
    settingsTabBar_->setExpanding(false);
    settingsTabBar_->setDrawBase(false);
    AppTheme::applyCompactFont(settingsTabBar_);

    auto* settingsStackContainer = new QWidget(this);
    settingsStackContainer->setObjectName(QStringLiteral("settingsStackContainer"));
    settingsStackLayout_ = new QStackedLayout(settingsStackContainer);
    settingsStackLayout_->setObjectName(QStringLiteral("settingsStackLayout"));
    settingsStackLayout_->setContentsMargins(0, 0, 0, 0);
    auto addSettingsTab = [this, settingsStackContainer](QWidget* page, const QString& title) {
        // Every page scrolls vertically instead of forcing the dialog taller
        // than the display. Horizontally the page normally takes the dialog
        // width, but at the 420 minimum some pages (Core's label column, the
        // subscription table) are wider than that, so the bar appears as
        // needed instead of the page clipping.
        auto* scrollArea = new QScrollArea(settingsStackContainer);
        scrollArea->setObjectName(
            QStringLiteral("settingsPageScrollArea_%1").arg(settingsPages_.size()));
        scrollArea->setWidgetResizable(true);
        scrollArea->setFrameShape(QFrame::NoFrame);
        scrollArea->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
        scrollArea->setWidget(page);
        settingsPages_.append(page);
        settingsStackLayout_->addWidget(scrollArea);
        settingsTabBar_->addTab(title);
    };
    addSettingsTab(generalSettingsPage_, tr("General"));
    addSettingsTab(subscriptionSettingsPage_, tr("Subscriptions"));
    addSettingsTab(routingSettingsPage_, tr("Routing"));
    addSettingsTab(coreSettingsPage_, tr("Core"));
    addSettingsTab(tunSettingsPage_, QStringLiteral("TUN"));
    addSettingsTab(dnsSettingsPage_, QStringLiteral("DNS"));

    connect(settingsTabBar_, &QTabBar::currentChanged, settingsStackLayout_, &QStackedLayout::setCurrentIndex);
    connect(settingsStackLayout_, &QStackedLayout::currentChanged, settingsTabBar_, &QTabBar::setCurrentIndex);

    const QList<QComboBox*> settingsCombos = settingsStackContainer->findChildren<QComboBox*>();
    for (QComboBox* combo : settingsCombos) {
        auto* popupView = new QListView(combo);
        popupView->setObjectName(QStringLiteral("settingsComboPopupView"));
        popupView->setMouseTracking(true);
        popupView->setUniformItemSizes(true);
        popupView->setSelectionRectVisible(false);
        popupView->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
        popupView->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        popupView->setFrameShape(QFrame::NoFrame);
        combo->setView(popupView);
    }

    auto* settingsTabBarContainer = new QWidget(this);
    settingsTabBarContainer->setObjectName(QStringLiteral("settingsTabBarContainer"));
    auto* settingsTabBarLayout = new QVBoxLayout(settingsTabBarContainer);
    settingsTabBarLayout->setContentsMargins(0, 0, 0, 0);
    settingsTabBarLayout->setSpacing(0);
    settingsTabBarLayout->addWidget(settingsTabBar_);

    // === Button Box with Backup / Restore ===
    // Both backup actions live in the action bar: they act on the saved
    // configuration as a whole, not on the General page's fields, and one
    // entry each beats a duplicate pair inside the backup section.
    backupNowButton_ = new QPushButton(tr("Back Up Now"), this);
    backupNowButton_->setObjectName(QStringLiteral("settingsBackupNowButton"));
    backupNowButton_->setToolTip(tr(
        "Backs up the last saved configuration. Unsaved edits in this dialog are "
        "not included; press OK first if they should be part of the backup."));
    AppTheme::applyCompactFont(backupNowButton_);
    connect(backupNowButton_, &QPushButton::clicked, this, [this]() {
        emit backupNowRequested();
    });

    restoreBackupButton_ = new QPushButton(tr("Restore Backup"), this);
    restoreBackupButton_->setObjectName(QStringLiteral("settingsRestoreBackupButton"));
    restoreBackupButton_->setToolTip(tr(
        "Closes Settings and restores a backup. Unsaved edits here are discarded; "
        "you will be asked first if there are any."));
    AppTheme::applyCompactFont(restoreBackupButton_);
    connect(restoreBackupButton_, &QPushButton::clicked, this, [this]() {
        requestRestoreBackup();
    });

    buttonBox_ = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    DialogUtils::localizeStandardDialogButtonBox(buttonBox_);
    AppTheme::applyCompactFont(buttonBox_);

    dirtyStatusLabel_ = new QLabel(this);
    dirtyStatusLabel_->setObjectName(QStringLiteral("settingsDirtyStatusLabel"));
    // The hint text is the widest item in the bottom bar; letting it shrink
    // (full text in the tooltip) is what lets the dialog reach its 420
    // minimum instead of the layout minimum overriding it.
    dirtyStatusLabel_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    AppTheme::applyCompactFont(dirtyStatusLabel_);
    {
        QPalette palette = dirtyStatusLabel_->palette();
        palette.setColor(QPalette::WindowText, QColor(AppTheme::mutedTextColor()));
        dirtyStatusLabel_->setPalette(palette);
    }

    auto* settingsActionBar = new QWidget(this);
    settingsActionBar->setObjectName(QStringLiteral("settingsActionBar"));
    auto* bottomLayout = new QHBoxLayout(settingsActionBar);
    bottomLayout->addWidget(backupNowButton_);
    bottomLayout->addWidget(restoreBackupButton_);
    bottomLayout->addWidget(dirtyStatusLabel_);
    bottomLayout->addStretch();
    bottomLayout->addWidget(buttonBox_);

    auto* rootLayout = new QVBoxLayout(this);
    rootLayout->addWidget(settingsTabBarContainer);
    rootLayout->addWidget(settingsStackContainer);
    rootLayout->addWidget(settingsActionBar);

    connect(buttonBox_, &QDialogButtonBox::accepted, this, [this]() {
        if (validatePages()) {
            accept();
        }
    });
    connect(buttonBox_, &QDialogButtonBox::rejected, this, &SettingsDialog::reject);

    connect(subscriptionSettingsPage_, &SubscriptionSettingsPageWidget::updateRequested, this, [this]() {
        updateSubRequested_ = true;
        updateSubRequestedIds_ = subscriptionSettingsPage_ == nullptr
            ? QStringList()
            : subscriptionSettingsPage_->selectedSubscriptionIds();
    });
    connect(tunSettingsPage_, &TunSettingsPageWidget::tunEnabledChanged, this, [this](bool enabled) {
        if (coreSettingsPage_ != nullptr) {
            coreSettingsPage_->setTunOptionsEnabled(enabled);
        }
    });
    // The sing-box "Global FakeIP" row lives on the Core page but is gated by the
    // shared FakeIP checkbox on the DNS page.
    connect(dnsSettingsPage_, &DnsSettingsPageWidget::fakeIpEnabledChanged, this, [this](bool enabled) {
        if (coreSettingsPage_ != nullptr) {
            coreSettingsPage_->setFakeIpEnabled(enabled);
        }
    });

    wireDirtyTracking();
    updateDirtyPresentation();
}

bool SettingsDialog::validatePages()
{
    struct PageCheck {
        QWidget* page;
        bool valid;
        QString error;
    };
    // Tab order, so the first problem the user meets is the first tab that
    // has one. Each page marks all of its own invalid fields; only the first
    // failing page is shown and focused.
    QList<PageCheck> checks;
    const auto addCheck = [&checks](QWidget* page, bool valid, const QString& error) {
        checks.append(PageCheck{page, valid, error});
    };
    QString error;
    addCheck(generalSettingsPage_, generalSettingsPage_->validate(&error), error);
    error.clear();
    addCheck(subscriptionSettingsPage_, subscriptionSettingsPage_->validate(&error), error);
    error.clear();
    addCheck(routingSettingsPage_, routingSettingsPage_->validate(&error), error);
    error.clear();
    addCheck(coreSettingsPage_, coreSettingsPage_->validate(&error), error);
    error.clear();
    addCheck(tunSettingsPage_, tunSettingsPage_->validate(&error), error);
    error.clear();
    addCheck(dnsSettingsPage_, dnsSettingsPage_->validate(&error), error);

    for (const PageCheck& check : checks) {
        if (check.valid) {
            continue;
        }
        const int index = settingsPages_.indexOf(check.page);
        if (index >= 0 && settingsTabBar_ != nullptr) {
            settingsTabBar_->setCurrentIndex(index);
        }
        // Validate again now that the page is visible, so focus and scrolling
        // land on the field instead of a hidden widget.
        QString ignored;
        if (check.page == generalSettingsPage_) {
            generalSettingsPage_->validate(&ignored);
        } else if (check.page == subscriptionSettingsPage_) {
            subscriptionSettingsPage_->validate(&ignored);
        } else if (check.page == routingSettingsPage_) {
            routingSettingsPage_->validate(&ignored);
        } else if (check.page == coreSettingsPage_) {
            coreSettingsPage_->validate(&ignored);
        } else if (check.page == tunSettingsPage_) {
            tunSettingsPage_->validate(&ignored);
        } else if (check.page == dnsSettingsPage_) {
            dnsSettingsPage_->validate(&ignored);
        }
        QMessageBox::warning(this, tr("Check this setting"), check.error);
        return false;
    }
    return true;
}

void SettingsDialog::markDirty()
{
    if (suppressDirty_ || dirty_) {
        return;
    }
    dirty_ = true;
    updateDirtyPresentation();
}

void SettingsDialog::updateDirtyPresentation()
{
    setWindowTitle(dirty_ ? tr("Settings *") : tr("Settings"));
    if (dirtyStatusLabel_ != nullptr) {
        const QString statusText = dirty_
            ? tr("Unsaved changes - click OK to save")
            : tr("Options are saved when you click OK");
        dirtyStatusLabel_->setText(statusText);
        dirtyStatusLabel_->setToolTip(statusText);
    }
}

// The one restore entry goes through here so the discard-edits semantics
// stay in one place.
void SettingsDialog::requestRestoreBackup()
{
    if (!confirmDiscardEdits(tr("Restore Backup"))) {
        return;
    }
    restoreBackupRequested_ = true;
    accept();
}

bool SettingsDialog::confirmDiscardEdits(const QString& actionText)
{
    if (!dirty_) {
        return true;
    }
    const QMessageBox::StandardButton answer = QMessageBox::question(
        this,
        tr("Discard unsaved changes?"),
        tr("You have unsaved changes in Settings. %1 will discard them. Continue?")
            .arg(actionText),
        QMessageBox::Yes | QMessageBox::No,
        QMessageBox::No);
    return answer == QMessageBox::Yes;
}

void SettingsDialog::reject()
{
    if (!confirmDiscardEdits(tr("Cancel"))) {
        return;
    }
    dirty_ = false;
    QDialog::reject();
}

void SettingsDialog::closeEvent(QCloseEvent* event)
{
    if (result() == QDialog::Accepted || confirmDiscardEdits(tr("Closing Settings"))) {
        dirty_ = false;
        QDialog::closeEvent(event);
        return;
    }
    event->ignore();
}

void SettingsDialog::wireDirtyTracking()
{
    // One connection per control, guarded by a property so rescanning after
    // setConfig (which rebuilds rows/cards) does not stack duplicates.
    const auto wireOnce = [](QWidget* widget) {
        if (widget == nullptr || widget->property("settingsDirtyWired").toBool()) {
            return false;
        }
        widget->setProperty("settingsDirtyWired", true);
        return true;
    };
    for (QCheckBox* check : findChildren<QCheckBox*>()) {
        if (wireOnce(check)) {
            connect(check, &QCheckBox::toggled, this, [this](bool) { markDirty(); });
        }
    }
    for (QComboBox* combo : findChildren<QComboBox*>()) {
        if (wireOnce(combo)) {
            connect(combo, QOverload<int>::of(&QComboBox::currentIndexChanged),
                this, [this](int) { markDirty(); });
            connect(combo, &QComboBox::currentTextChanged,
                this, [this](const QString&) { markDirty(); });
        }
    }
    for (QLineEdit* edit : findChildren<QLineEdit*>()) {
        if (wireOnce(edit)) {
            connect(edit, &QLineEdit::textChanged,
                this, [this](const QString&) { markDirty(); });
        }
    }
    for (QSpinBox* spin : findChildren<QSpinBox*>()) {
        if (wireOnce(spin)) {
            connect(spin, QOverload<int>::of(&QSpinBox::valueChanged),
                this, [this](int) { markDirty(); });
        }
    }
    for (QTextEdit* edit : findChildren<QTextEdit*>()) {
        if (wireOnce(edit)) {
            connect(edit, &QTextEdit::textChanged, this, [this]() { markDirty(); });
        }
    }
    for (QTableWidget* table : findChildren<QTableWidget*>()) {
        if (wireOnce(table)) {
            connect(table, &QTableWidget::itemChanged,
                this, [this](QTableWidgetItem*) { markDirty(); });
        }
    }
    // Buttons that edit the buffer. Immediate actions (core install/cancel,
    // subscription update, Restore, OK/Cancel) deliberately do not mark
    // dirty: they are not unsaved edits.
    for (QPushButton* button : findChildren<QPushButton*>()) {
        const QString name = button->objectName();
        const bool editsBuffer = name == QStringLiteral("settingsSubscriptionAddButton")
            || name == QStringLiteral("settingsSubscriptionRemoveButton")
            || name.startsWith(QStringLiteral("coreSetAllButton_"))
            || name.startsWith(QStringLiteral("routingBaseRouteCard_"));
        if (editsBuffer && wireOnce(button)) {
            connect(button, &QPushButton::clicked, this, [this](bool) { markDirty(); });
        }
    }
    for (QAction* action : findChildren<QAction*>()) {
        if (action->objectName().startsWith(QStringLiteral("moveSubscription"))
            && !action->property("settingsDirtyWired").toBool()) {
            action->setProperty("settingsDirtyWired", true);
            connect(action, &QAction::triggered, this, [this](bool) { markDirty(); });
        }
    }
}

QList<int> SettingsDialog::selectedSubRows() const
{
    return subscriptionSettingsPage_ == nullptr ? QList<int>() : subscriptionSettingsPage_->selectedRows();
}

QStringList SettingsDialog::selectedSubIds() const
{
    return updateSubRequestedIds_;
}

void SettingsDialog::setCoreVersion(CoreType coreType, const QString& version)
{
    if (coreSettingsPage_ != nullptr) {
        coreSettingsPage_->setCoreVersion(coreType, version);
    }
}

void SettingsDialog::beginCoreUpdate(CoreType coreType)
{
    const int coreIndex = coreSettingsTabIndex();
    if (settingsTabBar_ != nullptr) {
        settingsTabBar_->setCurrentIndex(coreIndex);
    }
    if (settingsStackLayout_ != nullptr) {
        settingsStackLayout_->setCurrentIndex(coreIndex);
    }
    if (coreSettingsPage_ != nullptr) {
        coreSettingsPage_->beginCoreUpdate(coreType);
    }
}

void SettingsDialog::setCoreUpdateProgress(CoreType coreType, const QString& message)
{
    if (coreSettingsPage_ != nullptr) {
        coreSettingsPage_->setCoreUpdateProgress(coreType, message);
    }
}

void SettingsDialog::setCoreUpdateDownloadProgress(CoreType coreType, qint64 bytesReceived, qint64 bytesTotal)
{
    if (coreSettingsPage_ != nullptr) {
        coreSettingsPage_->setCoreUpdateDownloadProgress(coreType, bytesReceived, bytesTotal);
    }
}

void SettingsDialog::markCoreUpdateCancelRequested(CoreType coreType)
{
    if (coreSettingsPage_ != nullptr) {
        coreSettingsPage_->markCoreUpdateCancelRequested(coreType);
    }
}

void SettingsDialog::finishCoreUpdate(CoreType coreType, bool success, const QString& message)
{
    if (coreSettingsPage_ != nullptr) {
        coreSettingsPage_->finishCoreUpdate(coreType, success, message);
    }
}

int SettingsDialog::coreSettingsTabIndex() const
{
    const int index = settingsPages_.indexOf(coreSettingsPage_);
    return index >= 0 ? index : 0;
}
