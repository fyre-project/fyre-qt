#pragma once

#include "fyre/qt/fyre_element_registry.h"
#include "fyre/qt/fyre_font_registry.h"
#include "fyre/qt/fyre_qt_types.h"
#include "fyre/qt/fyre_style_parser.h"

#include <QAbstractListModel>
#include <QHash>
#include <QMap>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>
#include <QVector>

#include <functional>
#include <optional>
#include <vector>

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

    fyre::bridge::ControlState controlState;
    quint32 interactionStates = 0;

    bool hasResolvedStyles = false;
    QStringList styleStatements;
    FyreQtStyle resolvedStyle;
};

struct LifecycleContext {
    QString errorMessage;
    int statusCode = 0;
    QString failedURL;
};

struct FyreStoreApplyResult {
    fyre::bridge::CommitApplyResult bridgeResult;
    QVector<fyre::bridge::NodeId> affectedNodes;
    QVector<fyre::bridge::NodeId> childListChangedNodes;
};

// Incremental QAbstractListModel for a node's child IDs (string-encoded uint64_t).
// Directly powers Qt Quick ListView virtualization (O(visible) delegates for 10,000+ rows).
class FyreChildListModel : public QAbstractListModel {
    Q_OBJECT

    Q_PROPERTY(int count READ rowCount NOTIFY countChanged)

public:
    enum Roles {
        NodeIdRole = Qt::UserRole + 1,
        IsStaticRole,
        StaticIdxRole,
    };

    explicit FyreChildListModel(QObject* parent = nullptr);

    [[nodiscard]] int rowCount(const QModelIndex& parent = QModelIndex()) const override;
    [[nodiscard]] QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;
    [[nodiscard]] QHash<int, QByteArray> roleNames() const override;

    Q_INVOKABLE QString idAt(int index) const;
    [[nodiscard]] const QVector<fyre::bridge::NodeId>& childIds() const { return m_childIds; }

    void syncChildren(const QVector<fyre::bridge::NodeId>& nextIds);
    void clear();

signals:
    void countChanged();

private:
    QVector<fyre::bridge::NodeId> m_childIds;
};

// Scoped per-node QObject proxy: notifies ONLY the single FyreNodeView bound to this nodeId
// when this node changes (O(changed_nodes) reactivity instead of whole-tree dataVersion storm).
class FyreNodeProxy : public QObject {
    Q_OBJECT

    Q_PROPERTY(QString nodeId READ nodeIdString CONSTANT)
    Q_PROPERTY(QVariantMap data READ data NOTIFY dataChanged)
    Q_PROPERTY(FyreChildListModel* childrenModel READ childrenModel CONSTANT)
    Q_PROPERTY(quint64 revision READ revision NOTIFY dataChanged)

public:
    using DataResolver = std::function<QVariantMap(fyre::bridge::NodeId)>;

    explicit FyreNodeProxy(
        fyre::bridge::NodeId id,
        DataResolver resolver,
        QObject* parent = nullptr);

    [[nodiscard]] fyre::bridge::NodeId rawNodeId() const { return m_nodeId; }
    [[nodiscard]] QString nodeIdString() const { return m_nodeIdStr; }
    [[nodiscard]] QVariantMap data() const;
    [[nodiscard]] FyreChildListModel* childrenModel() const { return m_childrenModel; }
    [[nodiscard]] quint64 revision() const { return m_revision; }

    void syncChildren(const QVector<fyre::bridge::NodeId>& childIds);
    void invalidate();

signals:
    void dataChanged();

private:
    fyre::bridge::NodeId m_nodeId = fyre::bridge::kInvalidNodeId;
    QString m_nodeIdStr;
    DataResolver m_resolver;
    FyreChildListModel* m_childrenModel = nullptr;
    mutable bool m_dataDirty = true;
    mutable QVariantMap m_cachedData;
    quint64 m_revision = 1;
};

class FyreStore {
public:
    explicit FyreStore(FyreElementRegistry* registry = nullptr);

    void setElementRegistry(FyreElementRegistry* registry) { m_registry = registry; }
    [[nodiscard]] FyreElementRegistry* elementRegistry() const;

    void clear(fyre::bridge::GeometrySnapshot* geometry = nullptr);
    void shrinkIfNeeded();
    void resetSequence() noexcept { m_bridgeStore.resetSequence(); }

    // Applies an atomic sequenced RenderCommit via hardened fyre::bridge::NodeStore
    // and updates derived Qt metadata in O(changed_nodes).
    [[nodiscard]] FyreStoreApplyResult applyCommit(
        const fyre::bridge::RenderCommit& commit,
        fyre::bridge::GeometrySnapshot* geometry = nullptr,
        bool reducedMotion = false);

    // Unidirectional local control edit tracking (NEVER mutates DOM attributes!).
    [[nodiscard]] uint64_t recordLocalControlEdit(
        fyre::bridge::NodeId nodeId,
        fyre::bridge::ControlState draftState);
    void setImeComposing(fyre::bridge::NodeId nodeId, bool composing) noexcept;

    void appendRuntimeDiagnostic(const Diagnostic& diag);
    void setTitle(const QString& title) { m_title = title; }

    [[nodiscard]] const fyre::bridge::NodeStore& bridgeStore() const { return m_bridgeStore; }
    [[nodiscard]] std::optional<fyre::bridge::NodeId> rootId() const { return m_bridgeStore.rootId(); }
    [[nodiscard]] std::optional<fyre::bridge::NodeId> focusedNodeId() const { return m_bridgeStore.focusedNodeId(); }
    [[nodiscard]] uint64_t lastAppliedSequence() const { return m_bridgeStore.lastAppliedSequence(); }
    [[nodiscard]] const QVector<FyreScrollCommand>& scrollCommands() const { return m_scrollCommands; }
    [[nodiscard]] std::optional<FyreScrollCommand> latestScrollCommand() const;
    void clearScrollCommands() { m_scrollCommands.clear(); }

    [[nodiscard]] const QHash<fyre::bridge::NodeId, FyreNode>& nodesById() const { return m_nodesById; }
    [[nodiscard]] const FyreNode* node(fyre::bridge::NodeId id) const;
    [[nodiscard]] const FyreNode* findByElementId(QStringView htmlId) const;
    [[nodiscard]] int nodeCount() const { return static_cast<int>(m_bridgeStore.nodeCount()); }
    [[nodiscard]] quint64 revision() const { return static_cast<quint64>(m_bridgeStore.lastAppliedSequence()); }
    [[nodiscard]] const QVector<Diagnostic>& diagnostics() const { return m_diagnostics; }
    [[nodiscard]] const QString& title() const { return m_title; }

    [[nodiscard]] QVariantMap serializeNode(
        fyre::bridge::NodeId id,
        const LifecycleContext& ctx = {},
        const FyreFontRegistry* fontRegistry = nullptr,
        bool includeChildrenRecursive = false) const;

    [[nodiscard]] QVariantMap serializeRoot(
        const LifecycleContext& ctx = {},
        const FyreFontRegistry* fontRegistry = nullptr) const;

    [[nodiscard]] QVariantMap createFrozenSnapshot(
        const LifecycleContext& ctx = {},
        const FyreFontRegistry* fontRegistry = nullptr) const;

    [[nodiscard]] QStringList childIdsStrings(fyre::bridge::NodeId id) const;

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
    void deriveNodeFromBridge(fyre::bridge::NodeId id);
    void rebuildAllDerivedNodes();
    void rebuildAggregatedDiagnostics();
    void sanitizeNodeAttributes(FyreNode& node, QVector<Diagnostic>& outDiagnostics) const;
    [[nodiscard]] QString computeDisplayText(const FyreNode& node, const LifecycleContext& ctx) const;

    FyreElementRegistry* m_registry = nullptr;
    fyre::bridge::NodeStore m_bridgeStore;
    QHash<fyre::bridge::NodeId, FyreNode> m_nodesById;
    QHash<fyre::bridge::NodeId, QVector<Diagnostic>> m_nodeDiagnostics;
    QVector<Diagnostic> m_runtimeDiagnostics;
    QVector<Diagnostic> m_diagnostics;
    quint64 m_scrollSeq = 0;
    QVector<FyreScrollCommand> m_scrollCommands;
    QString m_title;
};

} // namespace fyre::qt
