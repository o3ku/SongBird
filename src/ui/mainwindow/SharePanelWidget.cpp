#include "ui/mainwindow/SharePanelWidget.h"

#include <QApplication>
#include <QClipboard>
#include <QEvent>
#include <QHBoxLayout>
#include <QLabel>
#include <QPalette>
#include <QPixmap>
#include <QPushButton>
#include <QResizeEvent>
#include <QShowEvent>
#include <QSizePolicy>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

#include "ui/qr/QrCodeRenderer.h"
#include "ui/theme/AppTheme.h"

namespace {

constexpr int QrPreviewPadding = 10;

} // namespace

SharePanelWidget::SharePanelWidget(QWidget* parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("qrPanel"));
    setMinimumWidth(260);
    setMinimumHeight(0);

    auto* qrLayout = new QVBoxLayout(this);
    qrLayout->setContentsMargins(0, 0, 0, 0);
    qrLayout->setSpacing(0);

    shareContentPanel_ = new QWidget(this);
    shareContentPanel_->setObjectName(QStringLiteral("shareContentPanel"));
    shareContentPanel_->setMinimumWidth(260);
    shareContentPanel_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Expanding);
    auto* shareContentLayout = new QVBoxLayout(shareContentPanel_);
    shareContentLayout->setContentsMargins(0, 0, 0, 0);
    shareContentLayout->setSpacing(0);

    // Header row: just the close button at the top right. The panel is
    // opened from the server context menu, so it carries its own way out
    // instead of relying on a toolbar toggle.
    auto* headerLayout = new QHBoxLayout();
    headerLayout->setContentsMargins(0, 2, 4, 0);
    headerLayout->setSpacing(0);
    headerLayout->addStretch(1);
    shareCloseButton_ = new QToolButton(shareContentPanel_);
    shareCloseButton_->setObjectName(QStringLiteral("shareCloseButton"));
    shareCloseButton_->setToolTip(tr("Close"));
    shareCloseButton_->setAccessibleName(tr("Close"));
    shareCloseButton_->setAutoRaise(true);
    shareCloseButton_->setIconSize(QSize(14, 14));
    connect(shareCloseButton_, &QToolButton::clicked, this, &SharePanelWidget::closeRequested);
    headerLayout->addWidget(shareCloseButton_, 0);
    shareContentLayout->addLayout(headerLayout, 0);

    qrPlaceholder_ = new QLabel(tr("QR preview placeholder"), shareContentPanel_);
    qrPlaceholder_->setObjectName(QStringLiteral("qrPlaceholder"));
    qrPlaceholder_->setAlignment(Qt::AlignCenter);
    qrPlaceholder_->setMargin(QrPreviewPadding);
    qrPlaceholder_->setMinimumHeight(0);
    qrPlaceholder_->setMinimumWidth(260);
    qrPlaceholder_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Expanding);
    qrPlaceholder_->installEventFilter(this);
    shareContentLayout->addWidget(qrPlaceholder_, 1);

    shareStatusLabel_ = new QLabel(shareContentPanel_);
    shareStatusLabel_->setObjectName(QStringLiteral("shareStatusLabel"));
    shareStatusLabel_->setAlignment(Qt::AlignCenter);
    shareStatusLabel_->setWordWrap(true);
    shareStatusLabel_->setContentsMargins(6, 2, 6, 2);
    AppTheme::applyCompactFont(shareStatusLabel_);
    shareStatusLabel_->hide();
    shareContentLayout->addWidget(shareStatusLabel_, 0);

    // The raw URLs are not shown: a wall of wrapped link text under the QR
    // code helped nobody read it. One button copies them (all of them when
    // several nodes are selected); the QR tooltip still carries the first
    // URL for anyone who wants to eyeball it.
    shareCopyButton_ = new QPushButton(shareContentPanel_);
    shareCopyButton_->setObjectName(QStringLiteral("shareCopyButton"));
    shareCopyButton_->setCursor(Qt::PointingHandCursor);
    AppTheme::applyCompactFont(shareCopyButton_);
    connect(shareCopyButton_, &QPushButton::clicked, this, &SharePanelWidget::copyShareLinks);
    auto* copyLayout = new QHBoxLayout();
    copyLayout->setContentsMargins(10, 2, 10, 10);
    copyLayout->addWidget(shareCopyButton_, 1);
    shareContentLayout->addLayout(copyLayout, 0);

    refreshThemeAssets();
    qrLayout->addWidget(shareContentPanel_, 1);
    setVisible(previewVisible_);
}

void SharePanelWidget::setShareLinks(const QStringList& shareLinks)
{
    QStringList normalizedShareLinks;
    normalizedShareLinks.reserve(shareLinks.size());
    for (const QString& shareLink : shareLinks) {
        const QString trimmedShareLink = shareLink.trimmed();
        if (!trimmedShareLink.isEmpty()) {
            normalizedShareLinks.append(trimmedShareLink);
        }
    }

    const QString nextShareText = normalizedShareLinks.join(QChar('\n'));
    const QString nextFirstShareUrl = normalizedShareLinks.isEmpty()
        ? QString()
        : normalizedShareLinks.constFirst();
    if (shareText_ == nextShareText && firstShareUrl_ == nextFirstShareUrl) {
        refreshPreview();
        return;
    }

    shareText_ = nextShareText;
    firstShareUrl_ = nextFirstShareUrl;
    shareLinkCount_ = normalizedShareLinks.size();
    copiedFeedbackActive_ = false;
    if (copiedFeedbackTimer_ != nullptr) {
        copiedFeedbackTimer_->stop();
    }
    clearPreviewPixmap();
    refreshPreview();
}

void SharePanelWidget::setPreviewVisible(bool visible)
{
    previewVisible_ = visible;
    setVisible(visible);
    if (previewVisible_) {
        refreshPreview();
    } else {
        clearPreviewPixmap();
    }
}

bool SharePanelWidget::eventFilter(QObject* watched, QEvent* event)
{
    if (watched == qrPlaceholder_ && event != nullptr && event->type() == QEvent::Resize) {
        refreshPreview();
    }

    return QWidget::eventFilter(watched, event);
}

void SharePanelWidget::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);
    refreshPreview();
}

bool SharePanelWidget::previewVisible() const
{
    return previewVisible_;
}

void SharePanelWidget::showEvent(QShowEvent* event)
{
    QWidget::showEvent(event);
    refreshPreview();
}

void SharePanelWidget::refreshPreview()
{
    if (qrPlaceholder_ == nullptr || shareCopyButton_ == nullptr) {
        return;
    }

    shareCopyButton_->setText(shareLinkCount_ > 1
            ? tr("Click to copy %1 URLs").arg(shareLinkCount_)
            : tr("Click to copy URL"));
    shareCopyButton_->setEnabled(shareLinkCount_ > 0);
    refreshStatusLabel();

    if (shareText_.isEmpty()) {
        clearPreviewPixmap();
        qrPlaceholder_->setText(tr("QR preview placeholder"));
        qrPlaceholder_->setToolTip(QString());
        return;
    }

    if (!previewVisible_ || !isVisible()) {
        clearPreviewPixmap();
        return;
    }

    if (firstShareUrl_.isEmpty()) {
        clearPreviewPixmap();
        qrPlaceholder_->setText(tr("QR preview unavailable for this server."));
        qrPlaceholder_->setToolTip(QString());
        return;
    }

    const int qrMargin = qrPlaceholder_->margin() * 2;
    const int qrExtent = qMin(
        qMax(0, qrPlaceholder_->width() - qrMargin),
        qMax(0, qrPlaceholder_->height() - qrMargin));
    qrPlaceholder_->setText(QString());
    if (qrExtent <= 0) {
        clearPreviewPixmap();
        qrPlaceholder_->setToolTip(qrToolTipText());
        return;
    }

    if (cachedQrPixmap_.isNull()
        || cachedQrShareUrl_ != firstShareUrl_
        || cachedQrExtent_ != qrExtent) {
        cachedQrPixmap_ = QrCodeRenderer::render(firstShareUrl_, qrExtent);
        cachedQrShareUrl_ = firstShareUrl_;
        cachedQrExtent_ = qrExtent;
    }
    qrPlaceholder_->setPixmap(cachedQrPixmap_);
    if (cachedQrPixmap_.isNull()) {
        // The renderer returns null for a link too long to encode; say so
        // instead of leaving a blank square.
        qrPlaceholder_->setText(tr("QR preview unavailable for this server."));
    }
    qrPlaceholder_->setToolTip(qrToolTipText());
}

QString SharePanelWidget::defaultStatusText() const
{
    // Only the first selected link fits in a QR code. Saying so is the
    // difference between "the QR is wrong" and knowing which node a scan
    // will import.
    if (shareLinkCount_ > 1) {
        return tr("QR code shows link 1 of %1.").arg(shareLinkCount_);
    }
    return {};
}

QString SharePanelWidget::qrToolTipText() const
{
    if (shareLinkCount_ > 1) {
        return tr("QR code for link 1 of %1\n%2").arg(shareLinkCount_).arg(firstShareUrl_);
    }

    return firstShareUrl_;
}

void SharePanelWidget::copyShareLinks()
{
    if (shareText_.isEmpty() || QApplication::clipboard() == nullptr) {
        return;
    }
    QApplication::clipboard()->setText(shareText_);
    showCopiedFeedback();
}

void SharePanelWidget::showCopiedFeedback()
{
    // Copying used to be silent: the click selected nothing, showed
    // nothing, and the user could not tell whether it had worked.
    copiedFeedbackActive_ = true;
    if (shareStatusLabel_ != nullptr) {
        shareStatusLabel_->setText(shareLinkCount_ > 1
                ? tr("Copied %1 links.").arg(shareLinkCount_)
                : tr("Copied."));
        shareStatusLabel_->show();
    }
    refreshThemeAssets();

    if (copiedFeedbackTimer_ == nullptr) {
        copiedFeedbackTimer_ = new QTimer(this);
        copiedFeedbackTimer_->setSingleShot(true);
        copiedFeedbackTimer_->setInterval(1600);
        connect(copiedFeedbackTimer_, &QTimer::timeout, this, [this]() {
            copiedFeedbackActive_ = false;
            refreshStatusLabel();
            refreshThemeAssets();
        });
    }
    copiedFeedbackTimer_->start();
}

void SharePanelWidget::refreshStatusLabel()
{
    if (shareStatusLabel_ == nullptr || copiedFeedbackActive_) {
        return;
    }

    const QString text = defaultStatusText();
    shareStatusLabel_->setText(text);
    shareStatusLabel_->setVisible(!text.isEmpty());
}

void SharePanelWidget::refreshThemeAssets()
{
    if (shareCloseButton_ != nullptr) {
        shareCloseButton_->setIcon(AppTheme::themedSvgIcon(QStringLiteral(":/app/close.svg")));
    }
    if (shareStatusLabel_ == nullptr) {
        return;
    }

    QPalette statusPalette = shareStatusLabel_->palette();
    statusPalette.setColor(
        QPalette::WindowText,
        QColor(copiedFeedbackActive_ ? AppTheme::successColor() : AppTheme::mutedTextColor()));
    shareStatusLabel_->setPalette(statusPalette);
}

void SharePanelWidget::clearPreviewPixmap()
{
    cachedQrPixmap_ = QPixmap();
    cachedQrShareUrl_.clear();
    cachedQrExtent_ = 0;
    if (qrPlaceholder_ != nullptr) {
        qrPlaceholder_->setPixmap(QPixmap());
    }
}
