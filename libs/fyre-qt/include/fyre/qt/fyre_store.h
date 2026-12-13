#pragma once

#include "fyre/bridge/types.h"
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

struct FyreNode {
    fyre::bridge::NodeId id = fyre::bridge::kInvalidNodeId;
    fyre::bridge::NodeId parentId = fyre::bridge::kInvalidNodeId;
    fyre::bridge::NodeKind kind = fyre::bridge::NodeKind::Element;
    QString tag;
    QString canonicalTag;
    bool unknownTag = false;
    QString text;
    QMap<QString, QString> attributes;
    QVector<fyre::bridge::NodeId> children;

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
    FyreStore() = default;

    void clear();

    // Returns true if tree topology changed (ReplaceRoot, CreateNode/InsertChild, RemoveNode).
    bool applyCommit(const fyre::bridge::RenderCommit& commit);

    [[nodiscard]] std::optional<fyre::bridge::NodeId> rootId() const { return m_rootId; }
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

    [[nodiscard]] QVariantList childIdsVariant(fyre::bridge::NodeId id) const;

    [[nodiscard]] static QVariantMap serializeSubtreeNode(
        const fyre::bridge::SubtreeNode& root,
        const LifecycleContext& ctx = {},
        const FyreFontRegistry* fontRegistry = nullptr);

    [[nodiscard]] static bool isKnownTag(QStringView tag);
    [[nodiscard]] static QString resolveCanonicalTag(QStringView tag, bool* wasCasingTypo = nullptr, bool* wasUnknown = nullptr);

private:
    void insertSubtreeLocked(const fyre::bridge::SubtreeNode& subtree, fyre::bridge::NodeId parentId);
    void removeSubtreeRecursive(fyre::bridge::NodeId nodeId);
    void revalidateLiveTreeDiagnostics();
    QString computeDisplayText(const FyreNode& node, const LifecycleContext& ctx) const;

    std::optional<fyre::bridge::NodeId> m_rootId;
    QHash<fyre::bridge::NodeId, FyreNode> m_nodesById;
    QStringList m_styleTable;
    quint64 m_revision = 0;
    QString m_title;
    QMap<QString, QString> m_meta;
    QVector<fyre::bridge::FontFaceDescriptor> m_fontFaces;
    QVector<fyre::bridge::Diagnostic> m_commitDiagnostics;
    QVector<fyre::bridge::Diagnostic> m_diagnostics;
};

} // namespace fyre::qt
