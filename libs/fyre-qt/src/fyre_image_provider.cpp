#include "fyre/qt/fyre_image_provider.h"

#include <QLinearGradient>
#include <QPainter>
#include <QPainterPath>
#include <QRadialGradient>

#include <algorithm>
#include <cmath>

namespace fyre::qt {

FyreProceduralImageProvider::FyreProceduralImageProvider()
    : QQuickImageProvider(QQuickImageProvider::Image) {}

QImage FyreProceduralImageProvider::requestImage(
    const QString& id,
    QSize* size,
    const QSize& requestedSize) {
    const QString key = id.section(u'?', 0, 0).trimmed().toLower();
    const int width = requestedSize.width() > 0 ? std::clamp(requestedSize.width(), 64, 1920) : 480;
    const int height = requestedSize.height() > 0 ? std::clamp(requestedSize.height(), 64, 1080) : 280;

    QImage img = generateProceduralImage(key, QSize(width, height));
    if (size != nullptr) {
        *size = img.isNull() ? QSize() : img.size();
    }
    return img;
}

QImage FyreProceduralImageProvider::generateProceduralImage(const QString& name, const QSize& targetSize) {
    const QString key = name.trimmed().toLower();
    if (key.isEmpty() || key == QLatin1StringView("broken")) {
        return {};
    }

    const int w = std::max(64, targetSize.width());
    const int h = std::max(64, targetSize.height());

    if (key == QLatin1StringView("aurora")) {
        QImage img(w, h, QImage::Format_ARGB32_Premultiplied);
        QPainter p(&img);
        p.setRenderHint(QPainter::Antialiasing, true);

        QLinearGradient sky(0, 0, 0, h);
        sky.setColorAt(0.0, QColor(QStringLiteral("#0d1020")));
        sky.setColorAt(0.55, QColor(QStringLiteral("#1a1b2e")));
        sky.setColorAt(1.0, QColor(QStringLiteral("#131726")));
        p.fillRect(0, 0, w, h, sky);

        // Starfield
        p.setPen(Qt::NoPen);
        for (int i = 0; i < 42; ++i) {
            const double sx = std::fmod(i * 73.13 + 19.0, 100.0) / 100.0 * w;
            const double sy = std::fmod(i * 41.71 + 7.0, 62.0) / 100.0 * h;
            const double sr = (i % 3 == 0) ? 1.8 : 1.1;
            p.setBrush(QColor(220, 232, 255, 110 + (i % 4) * 35));
            p.drawEllipse(QPointF(sx, sy), sr, sr);
        }

        // Flowing Borealis ribbons
        auto drawRibbon = [&](double yOffset, const QColor& c1, const QColor& c2, double amp) {
            QPainterPath path;
            path.moveTo(0, h * yOffset);
            for (int x = 0; x <= w; x += 12) {
                const double t = static_cast<double>(x) / static_cast<double>(w);
                const double y = h * yOffset + std::sin(t * 6.28318 * 1.3 + yOffset * 8.0) * h * amp;
                path.lineTo(x, y);
            }
            path.lineTo(w, h * (yOffset + 0.34));
            for (int x = w; x >= 0; x -= 12) {
                const double t = static_cast<double>(x) / static_cast<double>(w);
                const double y = h * (yOffset + 0.24) + std::cos(t * 6.28318 * 1.1 + yOffset * 5.0) * h * (amp * 0.8);
                path.lineTo(x, y);
            }
            path.closeSubpath();

            QLinearGradient g(0, h * (yOffset - 0.1), w, h * (yOffset + 0.3));
            g.setColorAt(0.0, c1);
            g.setColorAt(0.5, c2);
            g.setColorAt(1.0, QColor(c1.red(), c1.green(), c1.blue(), 20));
            p.fillPath(path, g);
        };

        drawRibbon(0.20, QColor(125, 207, 255, 150), QColor(158, 206, 106, 120), 0.11);
        drawRibbon(0.32, QColor(122, 162, 247, 130), QColor(187, 154, 247, 140), 0.09);

        // Mountain silhouette
        QPainterPath mountains;
        mountains.moveTo(0, h);
        mountains.lineTo(0, h * 0.78);
        mountains.lineTo(w * 0.18, h * 0.62);
        mountains.lineTo(w * 0.36, h * 0.74);
        mountains.lineTo(w * 0.58, h * 0.56);
        mountains.lineTo(w * 0.79, h * 0.72);
        mountains.lineTo(w, h * 0.60);
        mountains.lineTo(w, h);
        mountains.closeSubpath();
        p.fillPath(mountains, QColor(QStringLiteral("#11131f")));

        return img;
    }

    if (key == QLatin1StringView("sunset")) {
        QImage img(w, h, QImage::Format_ARGB32_Premultiplied);
        QPainter p(&img);
        p.setRenderHint(QPainter::Antialiasing, true);

        QLinearGradient sky(0, 0, 0, h);
        sky.setColorAt(0.0, QColor(QStringLiteral("#1b1328")));
        sky.setColorAt(0.45, QColor(QStringLiteral("#64294f")));
        sky.setColorAt(0.75, QColor(QStringLiteral("#d65d4f")));
        sky.setColorAt(1.0, QColor(QStringLiteral("#fe8019")));
        p.fillRect(0, 0, w, h, sky);

        // Glowing sun disc
        const QPointF sunCenter(w * 0.5, h * 0.54);
        const double sunR = std::min(w, h) * 0.25;
        QRadialGradient glow(sunCenter, sunR * 1.9);
        glow.setColorAt(0.0, QColor(254, 195, 92, 160));
        glow.setColorAt(0.6, QColor(254, 128, 25, 65));
        glow.setColorAt(1.0, QColor(254, 128, 25, 0));
        p.setPen(Qt::NoPen);
        p.setBrush(glow);
        p.drawEllipse(sunCenter, sunR * 1.9, sunR * 1.9);

        QLinearGradient sunGrad(sunCenter.x(), sunCenter.y() - sunR, sunCenter.x(), sunCenter.y() + sunR);
        sunGrad.setColorAt(0.0, QColor(QStringLiteral("#fabd2f")));
        sunGrad.setColorAt(1.0, QColor(QStringLiteral("#fb4934")));
        p.setBrush(sunGrad);
        p.drawEllipse(sunCenter, sunR, sunR);

        // Horizon silhouette
        QPainterPath ridge;
        ridge.moveTo(0, h);
        ridge.lineTo(0, h * 0.74);
        ridge.lineTo(w * 0.25, h * 0.66);
        ridge.lineTo(w * 0.48, h * 0.75);
        ridge.lineTo(w * 0.72, h * 0.63);
        ridge.lineTo(w, h * 0.73);
        ridge.lineTo(w, h);
        ridge.closeSubpath();
        p.fillPath(ridge, QColor(QStringLiteral("#1d1620")));

        return img;
    }

    if (key == QLatin1StringView("emerald")) {
        QImage img(w, h, QImage::Format_ARGB32_Premultiplied);
        QPainter p(&img);
        p.setRenderHint(QPainter::Antialiasing, true);

        QLinearGradient bg(0, 0, w, h);
        bg.setColorAt(0.0, QColor(QStringLiteral("#142124")));
        bg.setColorAt(0.5, QColor(QStringLiteral("#223a39")));
        bg.setColorAt(1.0, QColor(QStringLiteral("#1b2b27")));
        p.fillRect(0, 0, w, h, bg);

        QRadialGradient bloom(w * 0.72, h * 0.28, std::max(w, h) * 0.65);
        bloom.setColorAt(0.0, QColor(167, 192, 128, 175));
        bloom.setColorAt(0.5, QColor(127, 187, 179, 85));
        bloom.setColorAt(1.0, QColor(20, 33, 36, 0));
        p.fillRect(0, 0, w, h, bloom);

        // Layered geometric glass facets
        p.setPen(Qt::NoPen);
        const QColor facets[3] = {
            QColor(131, 192, 146, 70),
            QColor(167, 192, 128, 55),
            QColor(127, 187, 179, 65),
        };
        for (int i = 0; i < 3; ++i) {
            QPainterPath poly;
            const double base = h * (0.42 + i * 0.17);
            poly.moveTo(0, base);
            poly.lineTo(w * (0.32 + i * 0.14), base - h * 0.16);
            poly.lineTo(w * (0.68 - i * 0.08), base + h * 0.08);
            poly.lineTo(w, base - h * 0.10);
            poly.lineTo(w, h);
            poly.lineTo(0, h);
            poly.closeSubpath();
            p.fillPath(poly, facets[i]);
        }

        return img;
    }

    return {};
}

} // namespace fyre::qt
