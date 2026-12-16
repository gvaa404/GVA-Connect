#include "Code.h"
#include <qrencode.h>
#include <memory>

QImage renderCode(const QString &text) {
    const auto bytes = text.toUtf8();
    std::unique_ptr<QRcode, decltype(&QRcode_free)> qr(
        QRcode_encodeString8bit(bytes.constData(), 0, QR_ECLEVEL_M), QRcode_free);
    if (!qr) return {};
    const int size = qr->width + 8;
    QImage image(size, size, QImage::Format_RGB32);
    image.fill(Qt::white);
    for (int y = 0; y < qr->width; ++y)
        for (int x = 0; x < qr->width; ++x)
            if (qr->data[y * qr->width + x] & 1)
                image.setPixel(x + 4, y + 4, qRgb(0, 0, 0));
    return image.scaled(size * 4, size * 4, Qt::KeepAspectRatio, Qt::FastTransformation);
}
