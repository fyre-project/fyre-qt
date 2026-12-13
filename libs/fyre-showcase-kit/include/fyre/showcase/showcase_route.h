#pragma once

#include <QString>
#include <QVariantList>
#include <QVariantMap>
#include <QVector>

#include <optional>

namespace fyre::showcase {

struct ShowcaseRoute {
    QString path;
    QString title;
    QString subtitle;
    QString section;
    QString icon;

    [[nodiscard]] QVariantMap toVariantMap() const;
    [[nodiscard]] bool operator==(const ShowcaseRoute& other) const = default;
};

[[nodiscard]] const QVector<ShowcaseRoute>& allShowcaseRoutes();
[[nodiscard]] QVariantList allShowcaseRoutesVariant();
[[nodiscard]] std::optional<ShowcaseRoute> findShowcaseRoute(QStringView path);

} // namespace fyre::showcase
