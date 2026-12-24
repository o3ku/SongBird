#include "ui/mainwindow/SharePanelWidget.h"

#include <QApplication>
#include <QClipboard>
#include <QEvent>
#include <QFrame>
#include <QLabel>
#include <QMouseEvent>
#include <QPalette>
#include <QPlainTextEdit>
#include <QPixmap>
#include <QResizeEvent>
#include <QShowEvent>
#include <QSizePolicy>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextOption>
#include <QTimer>
#include <QVBoxLayout>
#include <QtMath>

#include "ui/qr/QrCodeRenderer.h"
#include "ui/theme/AppTheme.h"

namespace {

constexpr int QrPreviewPadding = 10;
constexpr int ShareLinkHorizontalPadding = 6;
constexpr int ShareLinkBottomPadding = 10;

class ShareLinkTextEdit final : public QPlainTextEdit {
public:
    explicit ShareLinkTextEdit(QWidget* parent = nullptr)
        : QPlainTextEdit(parent)
    {
        setReadOnly(true);
        setFrameStyle(QFrame::NoFrame);
        setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        setLineWrapMode(QPlainTextEdit::WidgetWidth);
        setWordWrapMode(QTextOption::WrapAnywhere);
        setBackgroundVisible(false);
        setViewportMargins(ShareLinkHorizontalPadding, 0, ShareLinkHorizontalPadding, ShareLinkBottomPadding);
        setProperty("shareLinkBottomPadding", ShareLinkBottomPadding);
        document()->setDocumentMargin(0.0);

        connect(document(), &QTextDocument::contentsChanged, this, [this]() {
            updateGeometry();
        });
    }

    bool hasHeightForWidth() const override
    {
        return true;
    }

    int heightForWidth(int width) const override
    {
        return documentHeightForWidth(width);
    }

    QSize sizeHint() const override
    {
        const int widthHint = qMax(minimumWidth(), width() > 0 ? width() : minimumWidth());
        return QSize(QPlainTextEdit::sizeHint().width(), documentHeightForWidth(widthHint));
    }

    QSize minimumSizeHint() const override
    {
        const int minimumHeight = fontMetrics().lineSpacing() + ShareLinkBottomPadding;
        return QSize(QPlainTextEdit::minimumSizeHint().width(), minimumHeight);
    }

private:
    int documentHeightForWidth(int width) const
    {
        if (width <= 0) {
            return 0;
        }

        QTextDocument document;
        document.setDefaultFont(font());
        QTextOption option = document.defaultTextOption();
        option.setWrapMode(QTextOption::WrapAnywhere);
        document.setDefaultTextOption(option);
        document.setDocumentMargin(0.0);
        document.setPlainText(toPlainText());
        document.setTextWidth(qMax(0, width - (ShareLinkHorizontalPadding * 2)));
        return qCeil(document.size().height()) + ShareLinkBottomPadding;
    }
};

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
    refreshThemeAssets();
    shareStatusLabel_->hide();
    shareContentLayout->addWidget(shareStatusLabel_, 0);

    shareLinkLabel_ = new ShareLinkTextEdit(shareContentPanel_);
    shareLinkLabel_->setObjectName(QStringLiteral("shareLinkLabel"));
    shareLinkLabel_->setMinimumWidth(260);
    shareLinkLabel_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    // Mouse presses land on the viewport, not the text edit itself, so
    // the click-to-copy filter has to watch the viewport.
    shareLinkLabel_->viewport()->installEventFilter(this);
    // The links are click-to-copy; the cursor is the first hint of that.
    shareLinkLabel_->setCursor(Qt::PointingHandCursor);
    AppTheme::applyCompactFont(shareLinkLabel_);
    shareContentLayout->addWidget(shareLinkLabel_, 0);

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

    if (shareLinkLabel_ != nullptr && watched == shareLinkLabel_->viewport()
        && event != nullptr && event->type() == QEvent::MouseButtonPress) {
        auto* mouseEvent = static_cast<QMouseEvent*>(event);
        if (mouseEvent->button() == Qt::LeftButton && QApplication::clipboard() != nullptr) {
            const QTextCursor cursor = shareLinkLabel_->cursorForPosition(mouseEvent->pos());
            const QTextBlock block = cursor.block();
            const QString shareUrl = block.text().trimmed();
            if (!shareUrl.isEmpty()) {
                QApplication::clipboard()->setText(shareUrl);
                showCopiedFeedback(block.blockNumber() + 1);
                return true;
            }
        }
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
    if (qrPlaceholder_ == nullptr || shareLinkLabel_ == nullptr) {
        return;
    }

    if (shareText_.isEmpty()) {
        if (!shareLinkLabel_->toPlainText().isEmpty()) {
            shareLinkLabel_->clear();
        }
        shareLinkLabel_->setToolTip(QString());
        clearPreviewPixmap();
        qrPlaceholder_->setText(tr("QR preview placeholder"));
        qrPlaceholder_->setToolTip(QString());
        refreshStatusLabel();
        return;
    }

    if (shareLinkLabel_->toPlainText() != shareText_) {
        shareLinkLabel_->setPlainText(shareText_);
    }
    shareLinkLabel_->setToolTip(tr("Click a link to copy it."));
    refreshStatusLabel();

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
    if (shareLinkCount_ <= 0) {
        return {};
    }
    if (shareLinkCount_ == 1) {
        return tr("Click the link to copy it.");
    }

    // Only the first selected link fits in a QR code. Saying so is the
    // difference between "the QR is wrong" and knowing which node a scan
    // will import.
    return tr("QR code shows link 1 of %1. Click a link to copy it.").arg(shareLinkCount_);
}

QString SharePanelWidget::qrToolTipText() const
{
    if (shareLinkCount_ > 1) {
        return tr("QR code for link 1 of %1\n%2").arg(shareLinkCount_).arg(firstShareUrl_);
    }

    return firstShareUrl_;
}

void SharePanelWidget::showCopiedFeedback(int linkIndex)
{
    // Copying used to be silent: the click selected nothing, showed
    // nothing, and the user could not tell whether it had worked.
    copiedFeedbackActive_ = true;
    if (shareStatusLabel_ != nullptr) {
        shareStatusLabel_->setText(shareLinkCount_ > 1
                ? tr("Copied link %1 of %2.").arg(linkIndex).arg(shareLinkCount_)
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
