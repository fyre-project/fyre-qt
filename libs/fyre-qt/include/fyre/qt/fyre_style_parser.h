#pragma once

#include "fyre/bridge/types.h"

#include <QString>
#include <QStringList>
#include <QStringView>
#include <QVariantMap>
#include <QVector>

#include <optional>

namespace fyre::qt {

struct FyreQtStyle {
    QString color;
    QString background;
    QString borderColor;
    double borderWidth = -1.0;
    double radius = -1.0;

    double padTop = -1.0;
    double padRight = -1.0;
    double padBottom = -1.0;
    double padLeft = -1.0;

    double marginTop = -1.0;
    double marginRight = -1.0;
    double marginBottom = -1.0;
    double marginLeft = -1.0;

    double opacity = -1.0;
    double scale = -1.0;
    double rotation = 0.0;
    bool hasRotation = false;

    double width = -1.0;
    double height = -1.0;
    double minWidth = -1.0;
    double minHeight = -1.0;
    double maxWidth = -1.0;
    double maxHeight = -1.0;

    std::optional<bool> fillWidth;
    std::optional<bool> fillHeight;

    double fontSize = -1.0;
    int fontWeight = -1;
    QString fontFamily;
    std::optional<bool> fontItalic;
    std::optional<bool> fontMono;

    std::optional<bool> clip;
    std::optional<bool> visible;
    QString alignment;
    double spacing = -1.0;
    double elevation = -1.0;

    [[nodiscard]] bool hasPadding() const {
        return padTop >= 0.0 || padRight >= 0.0 || padBottom >= 0.0 || padLeft >= 0.0;
    }

    [[nodiscard]] bool hasMargins() const {
        return marginTop >= 0.0 || marginRight >= 0.0 || marginBottom >= 0.0 || marginLeft >= 0.0;
    }

    [[nodiscard]] QVariantMap toVariantMap(const QString& resolvedFontFamilyOverride = {}) const;
    [[nodiscard]] bool operator==(const FyreQtStyle& other) const = default;
};

class FyreQtStyleParser {
public:
    [[nodiscard]] static QStringList parseStatements(QStringView input);

    [[nodiscard]] static FyreQtStyle resolveStyle(
        const QStringList& statements,
        std::optional<fyre::bridge::NodeId> nodeId = std::nullopt,
        QVector<fyre::bridge::Diagnostic>* diagnostics = nullptr);

    [[nodiscard]] static FyreQtStyle resolveStyleString(
        QStringView input,
        std::optional<fyre::bridge::NodeId> nodeId = std::nullopt,
        QVector<fyre::bridge::Diagnostic>* diagnostics = nullptr);
};

} // namespace fyre::qt
