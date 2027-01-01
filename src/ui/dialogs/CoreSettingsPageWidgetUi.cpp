#include "ui/dialogs/CoreSettingsPageWidget.h"

#include <QCheckBox>
#include <QColor>
#include <QComboBox>
#include <QFontMetrics>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPalette>
#include <QProgressBar>
#include <QPushButton>
#include <QSizePolicy>
#include <QTabBar>
#include <QTabWidget>
#include <QVBoxLayout>

#include "runtime/ProtocolCoreCompat.h"
#include "ui/dialogs/CoreSettingsPageSupport.h"
#include "ui/dialogs/SettingsAdvancedSection.h"
#include "ui/theme/AppTheme.h"

namespace {

QLabel* makeMutedNote(QWidget* parent, const QString& text, const QString& objectName)
{
    auto* label = new QLabel(text, parent);
    label->setObjectName(objectName);
    label->setWordWrap(true);
    AppTheme::applyCompactFont(label);
    QPalette palette = label->palette();
    palette.setColor(QPalette::WindowText, QColor(AppTheme::mutedTextColor()));
    label->setPalette(palette);
    return label;
}

} // namespace

void CoreSettingsPageWidget::setupUi()
{
    auto* coreLayout = new QVBoxLayout(this);

    // One dropdown replaces the per-protocol matrix: Automatic keeps the
    // built-in per-protocol defaults, a named core handles every protocol
    // it supports (the rest keep their default).
    preferredCoreCombo_ = new QComboBox(this);
    preferredCoreCombo_->setObjectName(QStringLiteral("settingsPreferredCoreCombo"));
    preferredCoreCombo_->addItem(tr("Automatic"), static_cast<int>(CoreType::Unknown));
    for (const CoreType core : orderedCoreTypes()) {
        preferredCoreCombo_->addItem(coreTypeDisplayName(core), static_cast<int>(core));
    }
    preferredCoreCombo_->setToolTip(tr(
        "Automatic picks the recommended core for each protocol. Choosing a core "
        "uses it for every protocol it supports."));
    connect(preferredCoreCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged),
        this, [this](int) { preferredCoreTouched_ = true; });

    auto* preferredForm = new QFormLayout();
    preferredForm->setContentsMargins(0, 0, 0, 0);
    preferredForm->setRowWrapPolicy(QFormLayout::WrapLongRows);
    preferredForm->addRow(tr("Preferred core"), preferredCoreCombo_);
    coreLayout->addLayout(preferredForm);
    coreLayout->addWidget(makeMutedNote(
        this,
        tr("Install and update start immediately and are not undone by Cancel. "
           "The other options on this page are saved when you click OK."),
        QStringLiteral("coreStatusSectionNote")));

    enableCacheFile4SboxCheck_ = new QCheckBox(tr("Enable sing-box cache file"), this);
    enableCacheFile4SboxCheck_->setObjectName(QStringLiteral("settingsEnableCacheFile4SboxCheck"));

    mux4SboxProtocolCombo_ = new QComboBox(this);
    mux4SboxProtocolCombo_->setObjectName(QStringLiteral("settingsMux4SboxProtocolCombo"));
    for (const QString& option : CoreSettingsPageSupport::singBoxMuxProtocolOptions()) {
        if (option.isEmpty()) {
            mux4SboxProtocolCombo_->addItem(tr("(empty - no multiplexing)"), QString());
        } else {
            mux4SboxProtocolCombo_->addItem(option, option);
        }
    }

    xrayEnableFragmentCheck_ = new QCheckBox(tr("Enable fragmentation for TLS outbounds"), this);
    xrayEnableFragmentCheck_->setObjectName(QStringLiteral("settingsEnableFragmentCheck"));

    xrayDefaultUserAgentCombo_ = new QComboBox(this);
    xrayDefaultUserAgentCombo_->setObjectName(QStringLiteral("settingsDefaultUserAgentCombo"));
    xrayDefaultUserAgentCombo_->setEditable(true);
    for (const QString& option : CoreSettingsPageSupport::xrayUserAgentOptions()) {
        if (option.isEmpty()) {
            xrayDefaultUserAgentCombo_->addItem(tr("(empty - core default)"), QString());
        } else {
            xrayDefaultUserAgentCombo_->addItem(option, option);
        }
    }

    tunEnableLegacyProtectCheck_ =
        new QCheckBox(tr("Enable legacy protection (pre-socks relay for Xray)"), this);
    tunEnableLegacyProtectCheck_->setObjectName(QStringLiteral("settingsTunEnableLegacyProtectCheck"));
    legacyProtectDisabledReason_ = makeMutedNote(
        this,
        tr("Requires TUN mode on the TUN page."),
        QStringLiteral("settingsLegacyProtectDisabledReason"));

    AppTheme::applyCompactFont({
        preferredCoreCombo_,
        enableCacheFile4SboxCheck_,
        mux4SboxProtocolCombo_,
        xrayEnableFragmentCheck_,
        xrayDefaultUserAgentCombo_,
        tunEnableLegacyProtectCheck_});
    AppTheme::capComboBoxWidth(preferredCoreCombo_);
    AppTheme::capComboBoxWidth(mux4SboxProtocolCombo_);

    const QList<CoreType> allCores = orderedCoreTypes();
    const QFontMetrics coreLabelMetrics(font());
    int coreNameWidth = 0;
    for (const CoreType core : allCores) {
        coreNameWidth = qMax(
            coreNameWidth, coreLabelMetrics.horizontalAdvance(coreTypeDisplayName(core)));
    }
    const int coreStatusInfoWidth = coreLabelMetrics.horizontalAdvance(tr("Downloading...")) + 20;

    coreDetailTabs_ = new QTabWidget(this);
    coreDetailTabs_->setObjectName(QStringLiteral("coreDetailTabs"));
    AppTheme::applyCompactFont(coreDetailTabs_);
    coreDetailTabs_->setDocumentMode(true);
    coreDetailTabs_->tabBar()->setDrawBase(false);
    coreDetailTabs_->tabBar()->setExpanding(false);
    AppTheme::applyCompactFont(coreDetailTabs_->tabBar());

    for (const CoreType core : allCores) {
        const int coreKey = static_cast<int>(core);
        auto& row = coreStatusRows_[coreKey];

        row.page = new QWidget(coreDetailTabs_);
        row.page->setProperty("coreDetailPage", true);
        auto* pageLayout = new QVBoxLayout(row.page);
        pageLayout->setContentsMargins(9, 9, 9, 9);
        pageLayout->setSpacing(10);

        auto* statusRow = new QWidget(row.page);
        auto* statusLayout = new QHBoxLayout(statusRow);
        statusLayout->setContentsMargins(0, 0, 0, 0);
        statusLayout->setSpacing(12);

        auto* coreNameLabel = new QLabel(coreTypeDisplayName(core), row.page);
        coreNameLabel->setObjectName(QStringLiteral("coreNameLabel_%1").arg(coreKey));
        coreNameLabel->setMinimumWidth(coreNameWidth);
        row.versionLabel = new QLabel(row.page);
        row.versionLabel->setObjectName(QStringLiteral("coreVersionLabel_%1").arg(coreKey));
        row.statusLabel = new QLabel(row.page);
        row.statusLabel->setObjectName(QStringLiteral("coreStatusLabel_%1").arg(coreKey));
        row.downloadProgress = new QProgressBar(row.page);
        row.downloadProgress->setObjectName(QStringLiteral("coreDownloadProgress_%1").arg(coreKey));
        row.downloadProgress->setRange(0, 100);
        row.downloadProgress->setTextVisible(true);
        row.downloadProgress->setFixedWidth(coreStatusInfoWidth);
        row.downloadProgress->setVisible(false);
        row.downloadButton = new QPushButton(tr("Install"), row.page);
        row.downloadButton->setObjectName(QStringLiteral("coreDownloadButton_%1").arg(coreKey));
        row.cancelButton = new QPushButton(tr("Cancel"), row.page);
        row.cancelButton->setObjectName(QStringLiteral("coreCancelButton_%1").arg(coreKey));
        row.cancelButton->setToolTip(tr("Stop this update. The partial download is discarded."));
        row.cancelButton->setVisible(false);
        AppTheme::applyCompactFont({coreNameLabel, row.versionLabel, row.statusLabel, row.downloadProgress, row.downloadButton, row.cancelButton});
        connect(row.cancelButton, &QPushButton::clicked, this, [this, core]() {
            if (coreUpdateCancelHandler_) {
                coreUpdateCancelHandler_(core);
            }
        });
        row.downloadButton->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);

        auto* infoWidget = new QWidget(row.page);
        infoWidget->setFixedWidth(coreStatusInfoWidth);
        auto* infoLayout = new QVBoxLayout(infoWidget);
        infoLayout->setContentsMargins(0, 0, 0, 0);
        infoLayout->setSpacing(2);
        row.versionLabel->setFixedWidth(coreStatusInfoWidth);
        row.statusLabel->setFixedWidth(coreStatusInfoWidth);
        infoLayout->addWidget(row.versionLabel);
        infoLayout->addWidget(row.statusLabel);
        infoLayout->addWidget(row.downloadProgress);

        statusLayout->addWidget(coreNameLabel, 0, Qt::AlignLeft | Qt::AlignVCenter);
        statusLayout->addWidget(infoWidget, 0, Qt::AlignLeft | Qt::AlignVCenter);
        statusLayout->addWidget(row.downloadButton, 0, Qt::AlignLeft | Qt::AlignVCenter);
        statusLayout->addWidget(row.cancelButton, 0, Qt::AlignLeft | Qt::AlignVCenter);
        statusLayout->addStretch(1);
        pageLayout->addWidget(statusRow);
        pageLayout->addStretch(1);
        coreDetailTabs_->addTab(row.page, coreTypeDisplayName(core));

        connect(row.downloadButton, &QPushButton::clicked, this, [this, core]() {
            if (coreDownloadHandler_) {
                coreDownloadHandler_(core);
            }
        });
    }

    coreLayout->addWidget(coreDetailTabs_, 1);
    coreLayout->addSpacing(8);

    // Long-tail per-core options, collapsed: they keep round-tripping
    // stored values while staying out of a first-time user's way.
    advancedSection_ = new SettingsAdvancedSection(
        QStringLiteral("settingsCoreAdvancedSection"), this);
    QFormLayout* advancedForm = advancedSection_->formLayout();
    const auto addAdvancedSpanning = [advancedForm](QWidget* widget) {
        advancedForm->setWidget(advancedForm->rowCount(), QFormLayout::SpanningRole, widget);
    };
    addAdvancedSpanning(enableCacheFile4SboxCheck_);
    advancedForm->addRow(tr("Mux Protocol"), mux4SboxProtocolCombo_);
    addAdvancedSpanning(xrayEnableFragmentCheck_);
    advancedForm->addRow(tr("Default User-Agent"), xrayDefaultUserAgentCombo_);
    addAdvancedSpanning(tunEnableLegacyProtectCheck_);
    addAdvancedSpanning(legacyProtectDisabledReason_);
    coreLayout->addWidget(advancedSection_);
    coreLayout->addStretch();
}
