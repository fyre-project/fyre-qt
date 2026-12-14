#pragma once

#include "fyre/qt/fyre_qt_types.h"

#include <QMap>
#include <QString>
#include <QStringList>
#include <QStringView>
#include <QVariantMap>
#include <QVector>

#include <cstddef>
#include <functional>
#include <optional>

namespace fyre::qt {

enum class ModifierContext : quint8 {
    View = 0,
    Text = 1,
    Image = 2,
    Shape = 3,
    Event = 4,
};

enum class ElementModifierCategory : quint8 {
    Generic = 0,
    Text = 1,
    Image = 2,
    Shape = 3,
};

struct ParsedModifierCall {
    QString rawName;
    QString normalizedName;
    QString rawArgs;
    QStringList positional;
    QMap<QString, QString> named;
};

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
    double offsetX = 0.0;
    double offsetY = 0.0;
    bool hasOffset = false;
    double zIndex = 0.0;
    bool hasZIndex = false;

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
    std::optional<bool> underline;
    std::optional<bool> strikethrough;
    int lineLimit = -1;
    double kerning = 0.0;
    bool hasKerning = false;

    // Image-specific modifiers
    std::optional<bool> resizable;
    QString contentMode; // "fit" | "fill"

    // Shape-specific modifiers
    QString fillColor;
    QString strokeColor;
    double strokeWidth = -1.0;
    QString strokeBorderColor;
    double strokeBorderWidth = -1.0;
    double trimFrom = 0.0;
    double trimTo = 1.0;
    bool hasTrim = false;

    std::optional<bool> clip;
    std::optional<bool> visible;
    QString alignment;
    double spacing = -1.0;
    double elevation = -1.0;

    // Event-dispatching modifiers (onTapGesture, onLongPressGesture, onAppear, onDisappear, onSubmit, onHover, refreshable, task)
    QVariantMap eventHandlers;
    // Unidirectional presentation modifiers (sheet, alert, popover, fullScreenCover)
    // Driven strictly by one-way attr(...) or boolean values; dismiss dispatches CustomEvent upward.
    QVariantMap presentations;
    // Custom modifier extension bag
    QVariantMap customProperties;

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
    static constexpr std::size_t kMaxCacheEntries = 512;
    static constexpr qsizetype kMaxStyleInputBytes = 32 * 1024;
    static constexpr int kMaxModifiersPerNode = 128;

    using CustomModifierHandler = std::function<bool(const ParsedModifierCall&, FyreQtStyle&, QString& outError)>;

    static void registerCustomModifier(
        const QString& name,
        CustomModifierHandler handler,
        ModifierContext context = ModifierContext::View);
    static bool unregisterCustomModifier(const QString& name);
    [[nodiscard]] static bool hasModifier(QStringView name);
    [[nodiscard]] static QStringList registeredModifierNames();

    // Real signature-level `@supports (...)` probe
    [[nodiscard]] static bool probeModifierSignature(QStringView statement);

    // One-way `attr(name [type(<type>)][, fallback])` expansion helper
    [[nodiscard]] static QString expandAttrCalls(
        QStringView input,
        const QMap<QString, QString>& attributes);

    [[nodiscard]] static QStringList parseStatements(QStringView input);

    [[nodiscard]] static FyreQtStyle resolveStyle(
        const QStringList& statements,
        std::optional<fyre::bridge::NodeId> nodeId = std::nullopt,
        QVector<Diagnostic>* diagnostics = nullptr,
        ElementModifierCategory elementCategory = ElementModifierCategory::Generic,
        const QMap<QString, QString>* elementAttributes = nullptr);

    [[nodiscard]] static FyreQtStyle resolveStyleString(
        QStringView input,
        std::optional<fyre::bridge::NodeId> nodeId = std::nullopt,
        QVector<Diagnostic>* diagnostics = nullptr,
        ElementModifierCategory elementCategory = ElementModifierCategory::Generic,
        const QMap<QString, QString>* elementAttributes = nullptr);

    // 512-entry generation-invalidated LRU cache inspection & maintenance
    [[nodiscard]] static quint64 cacheHits();
    [[nodiscard]] static quint64 cacheMisses();
    [[nodiscard]] static std::size_t cacheSize();
    [[nodiscard]] static quint64 cacheGeneration();
    static void clearCache();
};

} // namespace fyre::qt
