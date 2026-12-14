#pragma once

#include "fyre/bridge/types.h"
#include "fyre/qt/fyre_element_registry.h"
#include "fyre/qt/fyre_font_registry.h"
#include "fyre/qt/fyre_style_parser.h"

#include <QHash>
#include <QMap>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>
#include <QVector>

#include <optional>

namespace fyre::qt {

struct FyreScrollCommand {
    enum class Kind {
        ScrollTo,
        ScrollIntoView,
    };

    quint64 sequence = 0;
    Kind kind = Kind::ScrollTo;
    fyre::bridge::NodeId nodeId = fyre::bridge::kInvalidNodeId;
    double x = 0.0;
    double y = 0.0;
    fyre::bridge::ScrollAnchor anchor = fyre::bridge::ScrollAnchor::Nearest;
    bool animated = false;

    [[nodiscard]] QVariantMap toVariantMap() const;
};

struct FyreNode {
    fyre::bridge::NodeId id = fyre::bridge::kInvalidNodeId;
    fyre::bridge::NodeId parentId = fyre::bridge::kInvalidNodeId;
    fyre::bridge::NodeKind kind = fyre::bridge::NodeKind::Element;
    QString tag;
    QString canonicalTag;
    QString builtInKind;
    QString qmlUrl;
    bool isBlockElement = false;
    bool isTextWrapping = false;
    bool unknownTag = false;
    QString text;
    QMap<QString, QString> attributes;
    QVector<fyre::bridge::NodeId> children;

    std::optional<fyre::bridge::ControlState> controlState;
    quint32 interactionStates = 0;

    bool hasInternedStyles = false;
    QVector<quint32> styleIds;
    QStringList styleStatements;
    FyreQtStyle resolvedStyle;
};

struct LifecycleContext {
    QString errorMessage;
    int statusCode = 0;
    QString failedURL;
};

class FyreStore {
public:
    explicit FyreStore(FyreElementRegistry* registry = nullptr);

    void setElementRegistry(FyreElementRegistry* registry) { m_registry = registry; }
    [[nodiscard]] FyreElementRegistry* elementRegistry() const;

    void clear();
    void shrinkIfNeeded();

    // Returns true if tree topology changed (ReplaceRoot, CreateNode/InsertChild, RemoveNode).
    bool applyCommit(
        const fyre::bridge::RenderCommit& commit,
        QVector<fyre::bridge::NodeId>* outRemovedNodeIds = nullptr);

    // Records runtime view/event fault diagnostics tied to live store
    void appendRuntimeDiagnostic(const fyre::bridge::Diagnostic& diag);

    [[nodiscard]] std::optional<fyre::bridge::NodeId> rootId() const { return m_rootId; }
    [[nodiscard]] std::optional<fyre::bridge::NodeId> focusedNodeId() const { return m_focusedNodeId; }
    [[nodiscard]] const QVector<FyreScrollCommand>& scrollCommands() const { return m_scrollCommands; }
    [[nodiscard]] std::optional<FyreScrollCommand> latestScrollCommand() const;
    void clearScrollCommands() { m_scrollCommands.clear(); }

    [[nodiscard]] const QHash<fyre::bridge::NodeId, FyreNode>& nodesById() const { return m_nodesById; }
    [[nodiscard]] const FyreNode* node(fyre::bridge::NodeId id) const;
    [[nodiscard]] const FyreNode* findByElementId(QStringView htmlId) const;
    [[nodiscard]] int nodeCount() const { return static_cast<int>(m_nodesById.size()); }
    [[nodiscard]] quint64 revision() const { return m_revision; }
    [[nodiscard]] const QStringList& styleTable() const { return m_styleTable; }
    [[nodiscard]] const QVector<fyre::bridge::Diagnostic>& diagnostics() const { return m_diagnostics; }
    [[nodiscard]] const QVector<fyre::bridge::FontFaceDescriptor>& fontFaces() const { return m_fontFaces; }
    [[nodiscard]] const QString& title() const { return m_title; }
    [[nodiscard]] const QMap<QString, QString>& meta() const { return m_meta; }

    [[nodiscard]] QVariantMap serializeNode(
        fyre::bridge::NodeId id,
        const LifecycleContext& ctx = {},
        const FyreFontRegistry* fontRegistry = nullptr,
        bool includeChildrenRecursive = true) const;

    [[nodiscard]] QVariantMap serializeRoot(
        const LifecycleContext& ctx = {},
        const FyreFontRegistry* fontRegistry = nullptr) const;

    // Deep frozen snapshot for navigation back-stack LRU cache
    [[nodiscard]] QVariantMap createFrozenSnapshot(
        const LifecycleContext& ctx = {},
        const FyreFontRegistry* fontRegistry = nullptr) const;

    [[nodiscard]] QVariantList childIdsVariant(fyre::bridge::NodeId id) const;

    [[nodiscard]] static QVariantMap serializeSubtreeNode(
        const fyre::bridge::SubtreeNode& root,
        const LifecycleContext& ctx = {},
        const FyreFontRegistry* fontRegistry = nullptr);

    [[nodiscard]] static bool isKnownTag(QStringView tag);
    [[nodiscard]] static QString resolveCanonicalTag(
        QStringView tag,
        bool* wasCasingTypo = nullptr,
        bool* wasUnknown = nullptr);

private:
    void insertSubtreeIterative(const fyre::bridge::SubtreeNode& subtree, fyre::bridge::NodeId parentId);
    void removeSubtreeIterative(
        fyre::bridge::NodeId nodeId,
        QVector<fyre::bridge::NodeId>* outRemovedNodeIds = nullptr);
    void sanitizeNodeAttributes(FyreNode& node, QVector<fyre::bridge::Diagnostic>& outDiagnostics) const;
    void revalidateLiveTreeDiagnostics();
    QString computeDisplayText(const FyreNode& node, const LifecycleContext& ctx) const;

    FyreElementRegistry* m_registry = nullptr;
    std::optional<fyre::bridge::NodeId> m_rootId;
    std::optional<fyre::bridge::NodeId> m_focusedNodeId;
    QHash<fyre::bridge::NodeId, FyreNode> m_nodesById;
    QStringList m_styleTable;
    quint64 m_revision = 0;
    quint64 m_scrollSeq = 0;
    QVector<FyreScrollCommand> m_scrollCommands;
    QString m_title;
    QMap<QString, QString> m_meta;
    QVector<fyre::bridge::FontFaceDescriptor> m_fontFaces;
    QVector<fyre::bridge::Diagnostic> m_commitDiagnostics;
    QVector<fyre::bridge::Diagnostic> m_runtimeDiagnostics;
    QVector<fyre::bridge::Diagnostic> m_diagnostics;
};

} // namespace fyre::qt
