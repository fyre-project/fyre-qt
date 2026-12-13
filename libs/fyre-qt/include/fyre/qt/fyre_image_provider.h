#pragma once

#include <QImage>
#include <QQuickImageProvider>
#include <QSize>
#include <QString>

namespace fyre::qt {

class FyreProceduralImageProvider : public QQuickImageProvider {
public:
    FyreProceduralImageProvider();

    QImage requestImage(const QString& id, QSize* size, const QSize& requestedSize) override;

    [[nodiscard]] static QImage generateProceduralImage(
        const QString& name,
        const QSize& targetSize = QSize(480, 280));
};

} // namespace fyre::qt
