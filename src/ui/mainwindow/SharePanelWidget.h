#pragma once

#include <QPixmap>
#include <QString>
#include <QStringList>
#include <QWidget>

class QLabel;
class QPushButton;
class QTimer;
class QToolButton;

class SharePanelWidget final : public QWidget {
    Q_OBJECT

public:
    explicit SharePanelWidget(QWidget* parent = nullptr);

    void setShareLinks(const QStringList& shareLinks);
    void setPreviewVisible(bool visible);
    bool previewVisible() const;

    // Re-reads the theme colour cached in the status label's palette.
    // Called by AppTheme::polishThemedWidgets() on every theme application.
    Q_INVOKABLE void refreshThemeAssets();

signals:
    // The panel's own close button: the owner turns the share preference
    // off, which hides the panel and persists the choice.
    void closeRequested();

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void showEvent(QShowEvent* event) override;

private:
    void refreshPreview();
    void clearPreviewPixmap();
    // The status line under the QR code: which link the QR shows when
    // several are selected, and the transient confirmation after copying.
    QString defaultStatusText() const;
    QString qrToolTipText() const;
    void copyShareLinks();
    void showCopiedFeedback();
    void refreshStatusLabel();

    QWidget* shareContentPanel_ = nullptr;
    QToolButton* shareCloseButton_ = nullptr;
    QLabel* qrPlaceholder_ = nullptr;
    QLabel* shareStatusLabel_ = nullptr;
    QPushButton* shareCopyButton_ = nullptr;
    QTimer* copiedFeedbackTimer_ = nullptr;
    QString shareText_;
    QString firstShareUrl_;
    int shareLinkCount_ = 0;
    bool copiedFeedbackActive_ = false;
    QPixmap cachedQrPixmap_;
    QString cachedQrShareUrl_;
    int cachedQrExtent_ = 0;
    bool previewVisible_ = false;
};
