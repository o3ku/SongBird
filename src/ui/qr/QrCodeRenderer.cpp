#include "ui/qr/QrCodeRenderer.h"

#include <optional>

#include <QColor>
#include <QGuiApplication>
#include <QImage>
#include <QPainter>
#include <QtGlobal>

#include "third_party/qrcodegen/qrcodegen.hpp"

QPixmap QrCodeRenderer::render(const QString& text, int size)
{
    if (text.trimmed().isEmpty() || size <= 0) {
        return {};
    }

    // encodeText throws qrcodegen::data_too_long past the ECC-MEDIUM capacity
    // (roughly 2-3 KB). A share link with long parameters reaches that easily,
    // and this runs on the GUI thread with no handler above it, so an uncaught
    // throw took the whole process -- core, system proxy and all -- down with
    // it. A null pixmap is the renderer's existing "cannot show this" answer;
    // the share panel turns it into its unavailable placeholder.
    std::optional<qrcodegen::QrCode> encoded;
    try {
        encoded = qrcodegen::QrCode::encodeText(
            text.toUtf8().constData(),
            qrcodegen::QrCode::Ecc::MEDIUM);
    } catch (const qrcodegen::data_too_long&) {
        return {};
    }
    const qrcodegen::QrCode& qr = *encoded;

    const int qrSize = qr.getSize();

    QImage image(qrSize, qrSize, QImage::Format_ARGB32);
    image.fill(Qt::white);

    for (int y = 0; y < qrSize; ++y) {
        for (int x = 0; x < qrSize; ++x) {
            if (qr.getModule(x, y)) {
                image.setPixelColor(x, y, Qt::black);
            }
        }
    }

    const qreal dpr = qMax(
        qreal(1.0),
        QGuiApplication::instance() ? qApp->devicePixelRatio() : qreal(1.0));
    const int physicalSize = qMax(1, qRound(size * dpr));

    QPixmap pixmap = QPixmap::fromImage(image.scaled(
        physicalSize,
        physicalSize,
        Qt::KeepAspectRatio,
        Qt::FastTransformation));
    pixmap.setDevicePixelRatio(dpr);
    return pixmap;
}
