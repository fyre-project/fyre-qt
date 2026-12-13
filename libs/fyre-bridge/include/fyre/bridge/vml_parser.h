#pragma once

#include "fyre/bridge/types.h"

#include <QMap>
#include <QString>
#include <QStringView>
#include <QVector>

#include <optional>
#include <variant>

namespace fyre::bridge {

struct VmlStylesheetLink {
    QString rel;
    QString type;
    QString href;
    QString media;

    [[nodiscard]] bool isStylesheet() const;
    [[nodiscard]] bool operator==(const VmlStylesheetLink& other) const = default;
};

struct VmlInlineStyle {
    QString type;
    QString media;
    QString content;

    [[nodiscard]] bool operator==(const VmlInlineStyle& other) const = default;
};

struct VmlStyleSource {
    std::variant<VmlStylesheetLink, VmlInlineStyle> source;

    [[nodiscard]] bool isLink() const { return std::holds_alternative<VmlStylesheetLink>(source); }
    [[nodiscard]] bool isInline() const { return std::holds_alternative<VmlInlineStyle>(source); }
    [[nodiscard]] const VmlStylesheetLink& asLink() const { return std::get<VmlStylesheetLink>(source); }
    [[nodiscard]] const VmlInlineStyle& asInline() const { return std::get<VmlInlineStyle>(source); }

    [[nodiscard]] bool operator==(const VmlStyleSource& other) const = default;
};

struct VmlHeadMetadata {
    QString title;
    QVector<VmlStylesheetLink> links;
    QVector<VmlInlineStyle> inlineStyles;
    QVector<VmlStyleSource> styleSources;
    QMap<QString, QString> meta;
    QVector<FontFaceDescriptor> fontFaces;
    QVector<LifecycleTemplate> lifecycleTemplates;

    [[nodiscard]] bool operator==(const VmlHeadMetadata& other) const = default;
};

struct ParsedVmlDocument {
    QString doctype;
    bool isFragment = false;
    VmlHeadMetadata head;
    SubtreeNode root;
    NodeId nextNodeId = 1;

    [[nodiscard]] bool operator==(const ParsedVmlDocument& other) const = default;
};

struct VmlParseResult {
    bool ok = false;
    std::optional<ParsedVmlDocument> document;
    QVector<Diagnostic> diagnostics;
};

class VmlParser {
public:
    [[nodiscard]] static VmlParseResult parse(QStringView vmlSource, NodeId startNodeId = 1);
    [[nodiscard]] static QString serializeSubtreeToXml(const SubtreeNode& node);
};

} // namespace fyre::bridge
