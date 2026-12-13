#include "fyre/qt/fyre_store.h"

#include <QLocale>
#include <QSet>

#include <algorithm>
#include <cmath>

namespace fyre::qt {

namespace {

using fyre::bridge::ClearStylesOp;
using fyre::bridge::CreateNodeOp;
using fyre::bridge::Diagnostic;
using fyre::bridge::DiagnosticSeverity;
using fyre::bridge::InsertChildOp;
using fyre::bridge::kInvalidNodeId;
using fyre::bridge::NodeId;
using fyre::bridge::NodeKind;
using fyre::bridge::RemoveAttributeOp;
using fyre::bridge::RemoveNodeOp;
using fyre::bridge::RenderCommit;
using fyre::bridge::RenderOp;
using fyre::bridge::ReplaceRootOp;
using fyre::bridge::SetAttributeOp;
using fyre::bridge::SetInternedStylesOp;
using fyre::bridge::SetTextOp;
using fyre::bridge::SubtreeNode;

const QHash<QString, QString>& canonicalTagLookup() {
    static const QHash<QString, QString> kMap = []() {
        const QStringList canonicalTags = {
            // Layouts & containers
            QStringLiteral("ColumnLayout"),
            QStringLiteral("VStack"),
            QStringLiteral("RowLayout"),
            QStringLiteral("HStack"),
            QStringLiteral("GridLayout"),
            QStringLiteral("Flow"),
            QStringLiteral("ScrollView"),
            QStringLiteral("Spacer"),
            QStringLiteral("Divider"),
            QStringLiteral("Rectangle"),
            QStringLiteral("Card"),
            QStringLiteral("ElevatedCard"),
            QStringLiteral("OutlinedCard"),
            QStringLiteral("Surface"),
            QStringLiteral("Frame"),
            QStringLiteral("Box"),
            QStringLiteral("Group"),
            // Text & fonts
            QStringLiteral("Text"),
            QStringLiteral("Label"),
            QStringLiteral("Markdown"),
            QStringLiteral("Badge"),
            QStringLiteral("Tag"),
            QStringLiteral("Code"),
            // Controls
            QStringLiteral("Button"),
            QStringLiteral("TonalButton"),
            QStringLiteral("OutlinedButton"),
            QStringLiteral("TextButton"),
            QStringLiteral("IconButton"),
            QStringLiteral("TextField"),
            QStringLiteral("PasswordField"),
            QStringLiteral("TextArea"),
            QStringLiteral("Switch"),
            QStringLiteral("CheckBox"),
            QStringLiteral("RadioButton"),
            QStringLiteral("Slider"),
            QStringLiteral("SpinBox"),
            QStringLiteral("TabBar"),
            QStringLiteral("TabButton"),
            QStringLiteral("ProgressBar"),
            QStringLiteral("BusyIndicator"),
            // Media & animations
            QStringLiteral("Image"),
            QStringLiteral("Icon"),
            QStringLiteral("AnimatedBox"),
            QStringLiteral("PhaseAnimator"),
            QStringLiteral("AnimatedCounter"),
            QStringLiteral("AnimatedVisibility"),
            // Navigation & overlays
            QStringLiteral("Link"),
            QStringLiteral("Modal"),
            QStringLiteral("Sheet"),
            QStringLiteral("Dialog"),
            // Structural VML document wrappers
            QStringLiteral("body"),
            QStringLiteral("vml"),
        };
        QHash<QString, QString> m;
        m.reserve(canonicalTags.size());
        for (const QString& tag : canonicalTags) {
            m.insert(tag.toLower(), tag);
        }
        return m;
    }();
    return kMap;
}

QString formatDisplayValue(const QString& rawText, const QMap<QString, QString>& attrs) {
    const QString fmt = attrs.value(QStringLiteral("format")).trimmed().toLower();
    if (fmt.isEmpty()) {
        return rawText;
    }

    if (fmt == QLatin1StringView("uppercase")) {
        return rawText.toUpper();
    }
    if (fmt == QLatin1StringView("lowercase")) {
        return rawText.toLower();
    }

    bool ok = false;
    const double numeric = rawText.trimmed().toDouble(&ok);
    if (!ok || !std::isfinite(numeric)) {
        return rawText;
    }

    const QLocale locale(QLocale::English, QLocale::UnitedStates);
    if (fmt == QLatin1StringView("currency")) {
        const QString code = attrs.value(QStringLiteral("currency"), QStringLiteral("USD")).trimmed().toUpper();
        QString symbol = QStringLiteral("$");
        int decimals = 2;
        if (code == QLatin1StringView("EUR")) {
            symbol = QStringLiteral("\u20AC");
        } else if (code == QLatin1StringView("GBP")) {
            symbol = QStringLiteral("\u00A3");
        } else if (code == QLatin1StringView("JPY")) {
            symbol = QStringLiteral("\u00A5");
            decimals = 0;
        }
        if (attrs.contains(QStringLiteral("decimals"))) {
            bool decOk = false;
            const int d = attrs.value(QStringLiteral("decimals")).toInt(&decOk);
            if (decOk && d >= 0 && d <= 6) {
                decimals = d;
            }
        }
        return symbol + locale.toString(numeric, 'f', decimals);
    }

    if (fmt == QLatin1StringView("percent")) {
        const double pct = (std::abs(numeric) <= 1.0 && attrs.value(QStringLiteral("scale")) != QLatin1StringView("100"))
            ? numeric * 100.0
            : numeric;
        int decimals = 1;
        if (attrs.contains(QStringLiteral("decimals"))) {
            bool decOk = false;
            const int d = attrs.value(QStringLiteral("decimals")).toInt(&decOk);
            if (decOk && d >= 0 && d <= 6) {
                decimals = d;
            }
        }
        return locale.toString(pct, 'f', decimals) + QStringLiteral("%");
    }

    if (fmt == QLatin1StringView("number")) {
        int decimals = 0;
        if (attrs.contains(QStringLiteral("decimals"))) {
            bool decOk = false;
            const int d = attrs.value(QStringLiteral("decimals")).toInt(&decOk);
            if (decOk && d >= 0 && d <= 6) {
                decimals = d;
            }
        }
        return locale.toString(numeric, 'f', decimals);
    }

    return rawText;
}

QString resolveContextText(QStringView contextKey, const LifecycleContext& ctx) {
    const QString key = contextKey.trimmed().toString();
    if (key == QLatin1StringView("errorMessage")) {
        return ctx.errorMessage.isEmpty() ? QStringLiteral("Unexpected error.") : ctx.errorMessage;
    }
    if (key == QLatin1StringView("statusCode")) {
        return ctx.statusCode > 0 ? QString::number(ctx.statusCode) : QStringLiteral("0");
    }
    if (key == QLatin1StringView("failedURL")) {
        return ctx.failedURL.isEmpty() ? QStringLiteral("/") : ctx.failedURL;
    }
    return {};
}

} // namespace

bool FyreStore::isKnownTag(QStringView tag) {
    const auto& map = canonicalTagLookup();
    const auto it = map.constFind(tag.toString().toLower());
    return it != map.cend() && it.value() == tag;
}

QString FyreStore::resolveCanonicalTag(QStringView tag, bool* wasCasingTypo, bool* wasUnknown) {
    if (wasCasingTypo != nullptr) {
        *wasCasingTypo = false;
    }
    if (wasUnknown != nullptr) {
        *wasUnknown = false;
    }

    const QString raw = tag.toString();
    const auto& map = canonicalTagLookup();
    const auto it = map.constFind(raw.toLower());
    if (it == map.cend()) {
        if (wasUnknown != nullptr) {
            *wasUnknown = true;
        }
        return raw;
    }
    if (it.value() != raw) {
        if (wasCasingTypo != nullptr) {
            *wasCasingTypo = true;
        }
    }
    return it.value();
}

void FyreStore::clear() {
    m_rootId.reset();
    m_nodesById.clear();
    m_styleTable.clear();
    m_revision = 0;
    m_title.clear();
    m_meta.clear();
    m_fontFaces.clear();
    m_commitDiagnostics.clear();
    m_diagnostics.clear();
}

void FyreStore::insertSubtreeLocked(const SubtreeNode& subtree, NodeId parentId) {
    FyreNode node;
    node.id = subtree.id;
    node.parentId = parentId;
    node.kind = subtree.kind;
    node.tag = subtree.tag;
    node.text = subtree.text;
    node.attributes = subtree.attributes;
    node.children.reserve(subtree.children.size());

    for (const SubtreeNode& child : subtree.children) {
        node.children.append(child.id);
    }

    m_nodesById.insert(node.id, std::move(node));

    for (const SubtreeNode& child : subtree.children) {
        insertSubtreeLocked(child, subtree.id);
    }
}

void FyreStore::removeSubtreeRecursive(NodeId nodeId) {
    const auto it = m_nodesById.find(nodeId);
    if (it == m_nodesById.end()) {
        return;
    }
    const QVector<NodeId> kids = it->children;
    m_nodesById.erase(it);
    for (NodeId childId : kids) {
        removeSubtreeRecursive(childId);
    }
}

bool FyreStore::applyCommit(const RenderCommit& commit) {
    bool topologyChanged = false;
    bool sawReplaceRoot = false;

    m_revision = commit.revision;
    m_styleTable = commit.styleTable;
    m_title = commit.title;
    m_meta = commit.meta;
    m_fontFaces = commit.fontFaces;

    QVector<Diagnostic> opDiagnostics;

    for (const RenderOp& op : commit.ops) {
        op.visit([&](const auto& payload) {
            using T = std::decay_t<decltype(payload)>;
            if constexpr (std::is_same_v<T, ReplaceRootOp>) {
                m_nodesById.clear();
                insertSubtreeLocked(payload.root, kInvalidNodeId);
                m_rootId = payload.root.id;
                topologyChanged = true;
                sawReplaceRoot = true;
            } else if constexpr (std::is_same_v<T, CreateNodeOp>) {
                if (payload.node.id != kInvalidNodeId) {
                    insertSubtreeLocked(payload.node, kInvalidNodeId);
                    topologyChanged = true;
                }
            } else if constexpr (std::is_same_v<T, InsertChildOp>) {
                auto parentIt = m_nodesById.find(payload.parentId);
                if (parentIt == m_nodesById.end()) {
                    opDiagnostics.append(Diagnostic{
                        DiagnosticSeverity::Warning,
                        QStringLiteral("QT_STORE_MISSING_PARENT"),
                        QStringLiteral("InsertChild ignored: parent node %1 not found.").arg(payload.parentId),
                        payload.parentId,
                    });
                    return;
                }

                NodeId insertedChildId = payload.childId;
                if (payload.node.has_value()) {
                    insertedChildId = payload.node->id;
                    insertSubtreeLocked(*payload.node, payload.parentId);
                    parentIt = m_nodesById.find(payload.parentId);
                } else {
                    auto childIt = m_nodesById.find(insertedChildId);
                    if (childIt == m_nodesById.end()) {
                        opDiagnostics.append(Diagnostic{
                            DiagnosticSeverity::Warning,
                            QStringLiteral("QT_STORE_MISSING_CHILD"),
                            QStringLiteral("InsertChild ignored: child node %1 not found.").arg(insertedChildId),
                            insertedChildId,
                        });
                        return;
                    }
                    // Detach from old parent if currently attached elsewhere.
                    const NodeId oldParentId = childIt->parentId;
                    if (oldParentId != kInvalidNodeId) {
                        if (auto oldP = m_nodesById.find(oldParentId); oldP != m_nodesById.end()) {
                            oldP->children.removeAll(insertedChildId);
                        }
                    }
                    childIt->parentId = payload.parentId;
                    parentIt = m_nodesById.find(payload.parentId);
                }

                if (parentIt != m_nodesById.end()) {
                    parentIt->children.removeAll(insertedChildId);
                    if (payload.index < 0 || payload.index >= parentIt->children.size()) {
                        parentIt->children.append(insertedChildId);
                    } else {
                        parentIt->children.insert(payload.index, insertedChildId);
                    }
                    topologyChanged = true;
                }
            } else if constexpr (std::is_same_v<T, RemoveNodeOp>) {
                auto it = m_nodesById.find(payload.nodeId);
                if (it == m_nodesById.end()) {
                    return;
                }
                const NodeId parentId = it->parentId;
                if (parentId != kInvalidNodeId) {
                    if (auto pIt = m_nodesById.find(parentId); pIt != m_nodesById.end()) {
                        pIt->children.removeAll(payload.nodeId);
                    }
                }
                if (m_rootId.has_value() && *m_rootId == payload.nodeId) {
                    m_rootId.reset();
                }
                removeSubtreeRecursive(payload.nodeId);
                topologyChanged = true;
            } else if constexpr (std::is_same_v<T, SetAttributeOp>) {
                if (auto it = m_nodesById.find(payload.nodeId); it != m_nodesById.end()) {
                    it->attributes.insert(payload.name, payload.value);
                }
            } else if constexpr (std::is_same_v<T, RemoveAttributeOp>) {
                if (auto it = m_nodesById.find(payload.nodeId); it != m_nodesById.end()) {
                    it->attributes.remove(payload.name);
                }
            } else if constexpr (std::is_same_v<T, SetTextOp>) {
                if (auto it = m_nodesById.find(payload.nodeId); it != m_nodesById.end()) {
                    it->text = payload.text;
                }
            } else if constexpr (std::is_same_v<T, SetInternedStylesOp>) {
                if (auto it = m_nodesById.find(payload.nodeId); it != m_nodesById.end()) {
                    it->styleIds = payload.styleIds;
                    it->styleStatements.clear();
                    it->styleStatements.reserve(payload.styleIds.size());
                    it->hasInternedStyles = true;
                    for (quint32 sid : payload.styleIds) {
                        if (static_cast<qsizetype>(sid) < commit.styleTable.size()) {
                            it->styleStatements.append(commit.styleTable[static_cast<qsizetype>(sid)]);
                        } else {
                            opDiagnostics.append(Diagnostic{
                                DiagnosticSeverity::Warning,
                                QStringLiteral("QT_STYLE_INVALID_ID"),
                                QStringLiteral("Style ID %1 out of range (styleTable size %2).")
                                    .arg(sid)
                                    .arg(commit.styleTable.size()),
                                payload.nodeId,
                            });
                        }
                    }
                }
            } else if constexpr (std::is_same_v<T, ClearStylesOp>) {
                if (auto it = m_nodesById.find(payload.nodeId); it != m_nodesById.end()) {
                    it->styleIds.clear();
                    it->styleStatements.clear();
                    it->hasInternedStyles = true;
                    it->resolvedStyle = FyreQtStyle{};
                }
            }
        });
    }

    if (sawReplaceRoot) {
        m_commitDiagnostics = commit.diagnostics;
    } else {
        m_commitDiagnostics = commit.diagnostics;
    }
    m_commitDiagnostics.append(opDiagnostics);

    revalidateLiveTreeDiagnostics();
    return topologyChanged;
}

void FyreStore::revalidateLiveTreeDiagnostics() {
    m_diagnostics = m_commitDiagnostics;

    // Traverse in deterministic pre-order starting from root (plus any detached nodes sorted by id).
    QVector<NodeId> order;
    order.reserve(m_nodesById.size());
    QSet<NodeId> visited;

    std::function<void(NodeId)> walk = [&](NodeId id) {
        if (visited.contains(id)) {
            return;
        }
        const auto it = m_nodesById.constFind(id);
        if (it == m_nodesById.cend()) {
            return;
        }
        visited.insert(id);
        order.append(id);
        for (NodeId childId : it->children) {
            walk(childId);
        }
    };

    if (m_rootId.has_value()) {
        walk(*m_rootId);
    }

    QVector<NodeId> detachedIds;
    for (auto it = m_nodesById.cbegin(); it != m_nodesById.cend(); ++it) {
        if (!visited.contains(it.key())) {
            detachedIds.append(it.key());
        }
    }
    std::sort(detachedIds.begin(), detachedIds.end());
    for (NodeId id : detachedIds) {
        walk(id);
    }

    for (NodeId id : order) {
        auto it = m_nodesById.find(id);
        if (it == m_nodesById.end()) {
            continue;
        }
        FyreNode& node = it.value();

        if (node.kind == NodeKind::Element) {
            bool casingTypo = false;
            bool unknown = false;
            node.canonicalTag = resolveCanonicalTag(node.tag, &casingTypo, &unknown);
            node.unknownTag = unknown;

            if (casingTypo) {
                m_diagnostics.append(Diagnostic{
                    DiagnosticSeverity::Warning,
                    QStringLiteral("QT_TAG_CASING_TYPO"),
                    QStringLiteral("Tag '<%1>' has non-canonical casing; expected '<%2>'.")
                        .arg(node.tag, node.canonicalTag),
                    node.id,
                });
            } else if (unknown) {
                m_diagnostics.append(Diagnostic{
                    DiagnosticSeverity::Warning,
                    QStringLiteral("QT_UNKNOWN_TAG"),
                    QStringLiteral("Unknown Qt Quick VML tag '<%1>' isolated safely.").arg(node.tag),
                    node.id,
                });
            }

            if (node.hasInternedStyles) {
                node.resolvedStyle = FyreQtStyleParser::resolveStyle(
                    node.styleStatements,
                    node.id,
                    &m_diagnostics);
            } else if (const auto styleIt = node.attributes.constFind(QStringLiteral("style"));
                       styleIt != node.attributes.cend() && !styleIt.value().trimmed().isEmpty()) {
                node.resolvedStyle = FyreQtStyleParser::resolveStyleString(
                    styleIt.value(),
                    node.id,
                    &m_diagnostics);
            } else {
                node.resolvedStyle = FyreQtStyle{};
            }
        } else {
            node.canonicalTag.clear();
            node.unknownTag = false;
        }
    }
}

const FyreNode* FyreStore::node(NodeId id) const {
    const auto it = m_nodesById.constFind(id);
    return it == m_nodesById.cend() ? nullptr : &it.value();
}

const FyreNode* FyreStore::findByElementId(QStringView htmlId) const {
    const QString target = htmlId.toString();
    for (auto it = m_nodesById.cbegin(); it != m_nodesById.cend(); ++it) {
        if (it->kind == NodeKind::Element && it->attributes.value(QStringLiteral("id")) == target) {
            return &it.value();
        }
    }
    return nullptr;
}

QString FyreStore::computeDisplayText(const FyreNode& node, const LifecycleContext& ctx) const {
    if (node.kind == NodeKind::Text) {
        return node.text;
    }

    QString baseText;
    if (const auto ctxIt = node.attributes.constFind(QStringLiteral("context"));
        ctxIt != node.attributes.cend() && !ctxIt.value().trimmed().isEmpty()) {
        baseText = resolveContextText(ctxIt.value(), ctx);
    } else if (const auto textIt = node.attributes.constFind(QStringLiteral("text"));
               textIt != node.attributes.cend()) {
        baseText = textIt.value();
    } else {
        // Concatenate direct text children.
        QString combined;
        for (NodeId childId : node.children) {
            if (const FyreNode* child = this->node(childId); child != nullptr && child->kind == NodeKind::Text) {
                combined.append(child->text);
            }
        }
        const bool preserve = node.canonicalTag == QLatin1StringView("Code")
            || node.canonicalTag == QLatin1StringView("Markdown")
            || node.attributes.value(QStringLiteral("xml:space")) == QLatin1StringView("preserve");
        baseText = preserve ? combined : combined.trimmed();
    }

    return formatDisplayValue(baseText, node.attributes);
}

QVariantMap FyreStore::serializeNode(
    NodeId id,
    const LifecycleContext& ctx,
    const FyreFontRegistry* fontRegistry,
    bool includeChildrenRecursive) const {
    const FyreNode* n = node(id);
    if (n == nullptr) {
        return {};
    }

    QVariantMap attrsMap;
    for (auto it = n->attributes.cbegin(); it != n->attributes.cend(); ++it) {
        attrsMap.insert(it.key(), it.value());
    }

    QString resolvedFontFamily;
    if (fontRegistry != nullptr && !n->resolvedStyle.fontFamily.isEmpty()) {
        resolvedFontFamily = fontRegistry->resolveFamily(n->resolvedStyle.fontFamily);
    } else if (fontRegistry != nullptr && n->attributes.contains(QStringLiteral("fontFamily"))) {
        resolvedFontFamily = fontRegistry->resolveFamily(n->attributes.value(QStringLiteral("fontFamily")));
    }

    QVariantList childIds;
    QVariantList childrenList;
    childIds.reserve(n->children.size());
    if (includeChildrenRecursive) {
        childrenList.reserve(n->children.size());
    }
    for (NodeId cid : n->children) {
        childIds.append(QVariant::fromValue(static_cast<qulonglong>(cid)));
        if (includeChildrenRecursive) {
            childrenList.append(serializeNode(cid, ctx, fontRegistry, true));
        }
    }

    QVariantMap out;
    out.insert(QStringLiteral("id"), QVariant::fromValue(static_cast<qulonglong>(n->id)));
    out.insert(QStringLiteral("kind"), fyre::bridge::toWireString(n->kind));
    out.insert(QStringLiteral("tag"), n->tag);
    out.insert(QStringLiteral("canonicalTag"), n->canonicalTag);
    out.insert(QStringLiteral("unknownTag"), n->unknownTag);
    out.insert(QStringLiteral("text"), n->text);
    out.insert(QStringLiteral("displayText"), computeDisplayText(*n, ctx));
    out.insert(QStringLiteral("attrs"), attrsMap);
    out.insert(QStringLiteral("style"), n->resolvedStyle.toVariantMap(resolvedFontFamily));
    out.insert(QStringLiteral("childIds"), childIds);
    if (includeChildrenRecursive) {
        out.insert(QStringLiteral("children"), childrenList);
    }
    return out;
}

QVariantMap FyreStore::serializeRoot(
    const LifecycleContext& ctx,
    const FyreFontRegistry* fontRegistry) const {
    if (!m_rootId.has_value()) {
        return {};
    }
    return serializeNode(*m_rootId, ctx, fontRegistry, true);
}

QVariantList FyreStore::childIdsVariant(NodeId id) const {
    const FyreNode* n = node(id);
    if (n == nullptr) {
        return {};
    }
    QVariantList out;
    out.reserve(n->children.size());
    for (NodeId cid : n->children) {
        out.append(QVariant::fromValue(static_cast<qulonglong>(cid)));
    }
    return out;
}

QVariantMap FyreStore::serializeSubtreeNode(
    const SubtreeNode& root,
    const LifecycleContext& ctx,
    const FyreFontRegistry* fontRegistry) {
    FyreStore temp;
    RenderCommit synthetic;
    synthetic.revision = 1;
    synthetic.ops.append(RenderOp::replaceRoot(root));
    temp.applyCommit(synthetic);
    return temp.serializeRoot(ctx, fontRegistry);
}

} // namespace fyre::qt
