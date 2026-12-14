#include "fyre/qt/fyre_store.h"

#include "fyre/qt/fyre_diagnostics.h"

#include <QLocale>
#include <QSet>
#include <QUrl>

#include <algorithm>
#include <cmath>
#include <stack>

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
using fyre::bridge::ScrollIntoViewOp;
using fyre::bridge::ScrollToOp;
using fyre::bridge::SetAttributeOp;
using fyre::bridge::SetControlStateOp;
using fyre::bridge::SetFocusOp;
using fyre::bridge::SetInteractionStatesOp;
using fyre::bridge::SetInternedStylesOp;
using fyre::bridge::SetResolvedStylesOp;
using fyre::bridge::SetTextOp;
using fyre::bridge::SubtreeNode;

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

bool isUnsafeAttributeUrl(const QString& raw) {
    const QString trimmed = raw.trimmed();
    if (trimmed.isEmpty()) {
        return false;
    }
    QString stripped;
    stripped.reserve(trimmed.size());
    for (QChar ch : trimmed) {
        if (ch.unicode() >= 0x20 && !ch.isSpace()) {
            stripped.append(ch.toLower());
        }
    }
    return stripped.startsWith(QLatin1StringView("javascript:"))
        || stripped.startsWith(QLatin1StringView("vbscript:"))
        || stripped.startsWith(QLatin1StringView("file://"));
}

} // namespace

QVariantMap FyreScrollCommand::toVariantMap() const {
    return QVariantMap{
        {QStringLiteral("sequence"), QVariant::fromValue(static_cast<qulonglong>(sequence))},
        {QStringLiteral("kind"), kind == Kind::ScrollTo ? QStringLiteral("scrollTo") : QStringLiteral("scrollIntoView")},
        {QStringLiteral("nodeId"), QVariant::fromValue(static_cast<qulonglong>(nodeId))},
        {QStringLiteral("x"), x},
        {QStringLiteral("y"), y},
        {QStringLiteral("anchor"), fyre::bridge::toWireString(anchor)},
        {QStringLiteral("animated"), animated},
    };
}

FyreStore::FyreStore(FyreElementRegistry* registry)
    : m_registry(registry) {}

FyreElementRegistry* FyreStore::elementRegistry() const {
    return m_registry != nullptr ? m_registry : &FyreElementRegistry::shared();
}

bool FyreStore::isKnownTag(QStringView tag) {
    return FyreElementRegistry::shared().isKnownTag(tag);
}

QString FyreStore::resolveCanonicalTag(QStringView tag, bool* wasCasingTypo, bool* wasUnknown) {
    return FyreElementRegistry::shared().resolveCanonicalTag(tag, wasCasingTypo, wasUnknown);
}

void FyreStore::clear() {
    m_rootId.reset();
    m_focusedNodeId.reset();
    m_nodesById.clear();
    m_styleTable.clear();
    m_revision = 0;
    m_scrollCommands.clear();
    m_title.clear();
    m_meta.clear();
    m_fontFaces.clear();
    m_commitDiagnostics.clear();
    m_runtimeDiagnostics.clear();
    m_diagnostics.clear();
}

void FyreStore::shrinkIfNeeded() {
    m_nodesById.squeeze();
    m_scrollCommands.squeeze();
    m_commitDiagnostics.squeeze();
    m_runtimeDiagnostics.squeeze();
    m_diagnostics.squeeze();
}

std::optional<FyreScrollCommand> FyreStore::latestScrollCommand() const {
    if (m_scrollCommands.isEmpty()) {
        return std::nullopt;
    }
    return m_scrollCommands.back();
}

void FyreStore::appendRuntimeDiagnostic(const Diagnostic& diag) {
    m_runtimeDiagnostics.append(diag);
    m_diagnostics.append(diag);
    FyreDiagnostics::shared().emitDiagnostic(diag);
}

void FyreStore::insertSubtreeIterative(const SubtreeNode& subtree, NodeId parentId) {
    struct Entry {
        const SubtreeNode* src;
        NodeId parent;
    };
    QVector<Entry> stack;
    stack.append(Entry{&subtree, parentId});

    while (!stack.isEmpty()) {
        const Entry cur = stack.back();
        stack.pop_back();

        FyreNode node;
        node.id = cur.src->id;
        node.parentId = cur.parent;
        node.kind = cur.src->kind;
        node.tag = cur.src->tag;
        node.text = cur.src->text;
        node.attributes = cur.src->attributes;
        node.controlState = cur.src->controlState;
        node.interactionStates = cur.src->interactionStates;
        node.children.reserve(cur.src->children.size());

        for (const SubtreeNode& child : cur.src->children) {
            node.children.append(child.id);
        }

        m_nodesById.insert(node.id, std::move(node));

        for (qsizetype i = cur.src->children.size(); i > 0; --i) {
            stack.append(Entry{&cur.src->children[i - 1], cur.src->id});
        }
    }
}

void FyreStore::removeSubtreeIterative(NodeId nodeId, QVector<NodeId>* outRemovedNodeIds) {
    QVector<NodeId> stack;
    stack.append(nodeId);
    while (!stack.isEmpty()) {
        const NodeId curId = stack.back();
        stack.pop_back();
        const auto it = m_nodesById.find(curId);
        if (it == m_nodesById.end()) {
            continue;
        }
        for (NodeId childId : it->children) {
            stack.append(childId);
        }
        if (m_focusedNodeId.has_value() && *m_focusedNodeId == curId) {
            m_focusedNodeId.reset();
        }
        if (outRemovedNodeIds != nullptr) {
            outRemovedNodeIds->append(curId);
        }
        m_nodesById.erase(it);
    }
}

void FyreStore::sanitizeNodeAttributes(FyreNode& node, QVector<Diagnostic>& outDiagnostics) const {
    static const QStringList kNonNegativeAttrs = {
        QStringLiteral("width"),
        QStringLiteral("height"),
        QStringLiteral("spacing"),
        QStringLiteral("size"),
        QStringLiteral("columns"),
        QStringLiteral("duration"),
        QStringLiteral("step"),
        QStringLiteral("stepSize"),
    };
    static const QStringList kNumericAttrs = {
        QStringLiteral("value"),
        QStringLiteral("from"),
        QStringLiteral("to"),
        QStringLiteral("min"),
        QStringLiteral("max"),
        QStringLiteral("offsetX"),
        QStringLiteral("targetScale"),
        QStringLiteral("targetRotation"),
        QStringLiteral("targetOpacity"),
    };
    static const QStringList kUrlAttrs = {
        QStringLiteral("href"),
        QStringLiteral("src"),
        QStringLiteral("source"),
        QStringLiteral("url"),
        QStringLiteral("destination"),
    };

    // Only enforce numeric check on `value` for numeric controls/indicators, NOT TextField/DatePicker/ColorPicker!
    const bool valueIsNumericControl =
        node.canonicalTag == QLatin1StringView("Slider")
        || node.canonicalTag == QLatin1StringView("SpinBox")
        || node.canonicalTag == QLatin1StringView("Stepper")
        || node.canonicalTag == QLatin1StringView("ProgressBar")
        || node.canonicalTag == QLatin1StringView("Gauge")
        || node.canonicalTag == QLatin1StringView("AnimatedCounter");

    for (const QString& key : kNonNegativeAttrs) {
        auto it = node.attributes.find(key);
        if (it == node.attributes.end() || it->trimmed().isEmpty()) {
            continue;
        }
        bool ok = false;
        const double val = it->trimmed().toDouble(&ok);
        if (!ok || !std::isfinite(val) || val < 0.0) {
            const Diagnostic d{
                DiagnosticSeverity::Warning,
                QString(DiagnosticCodes::kAttributeSanitized),
                QStringLiteral("Sanitized invalid attribute %1=\"%2\" on <%3>.")
                    .arg(key, *it, node.tag),
                node.id,
            };
            outDiagnostics.append(d);
            FyreDiagnostics::shared().emitDiagnostic(d);
            *it = (key == QLatin1StringView("columns") || key == QLatin1StringView("step") || key == QLatin1StringView("stepSize"))
                ? QStringLiteral("1")
                : QStringLiteral("0");
        }
    }

    for (const QString& key : kNumericAttrs) {
        if (key == QLatin1StringView("value") && !valueIsNumericControl) {
            continue;
        }
        auto it = node.attributes.find(key);
        if (it == node.attributes.end() || it->trimmed().isEmpty()) {
            continue;
        }
        bool ok = false;
        const double val = it->trimmed().toDouble(&ok);
        if (!ok || !std::isfinite(val)) {
            const Diagnostic d{
                DiagnosticSeverity::Warning,
                QString(DiagnosticCodes::kAttributeSanitized),
                QStringLiteral("Sanitized non-finite numeric attribute %1=\"%2\" on <%3>.")
                    .arg(key, *it, node.tag),
                node.id,
            };
            outDiagnostics.append(d);
            FyreDiagnostics::shared().emitDiagnostic(d);
            *it = QStringLiteral("0");
        } else if (key == QLatin1StringView("targetOpacity") && (val < 0.0 || val > 1.0)) {
            const Diagnostic d{
                DiagnosticSeverity::Warning,
                QString(DiagnosticCodes::kAttributeSanitized),
                QStringLiteral("Clamped out-of-range targetOpacity=\"%1\" on <%2>.").arg(*it, node.tag),
                node.id,
            };
            outDiagnostics.append(d);
            FyreDiagnostics::shared().emitDiagnostic(d);
            *it = QString::number(std::clamp(val, 0.0, 1.0));
        }
    }

    for (const QString& key : kUrlAttrs) {
        auto it = node.attributes.find(key);
        if (it == node.attributes.end()) {
            continue;
        }
        if (isUnsafeAttributeUrl(*it)) {
            const Diagnostic d{
                DiagnosticSeverity::Warning,
                QString(DiagnosticCodes::kAttributeSanitized),
                QStringLiteral("Blocked unsafe URL scheme in attribute %1=\"%2\" on <%3>.")
                    .arg(key, *it, node.tag),
                node.id,
            };
            outDiagnostics.append(d);
            FyreDiagnostics::shared().emitDiagnostic(d);
            *it = QString{};
        }
    }
}

bool FyreStore::applyCommit(const RenderCommit& commit, QVector<NodeId>* outRemovedNodeIds) {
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
                m_focusedNodeId.reset();
                m_runtimeDiagnostics.clear();
                insertSubtreeIterative(payload.root, kInvalidNodeId);
                m_rootId = payload.root.id;
                topologyChanged = true;
                sawReplaceRoot = true;
            } else if constexpr (std::is_same_v<T, CreateNodeOp>) {
                if (payload.node.id != kInvalidNodeId) {
                    insertSubtreeIterative(payload.node, kInvalidNodeId);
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
                    insertSubtreeIterative(*payload.node, payload.parentId);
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
                removeSubtreeIterative(payload.nodeId, outRemovedNodeIds);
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
                                QString(DiagnosticCodes::kModifierSyntaxOrBudget),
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
            } else if constexpr (std::is_same_v<T, SetControlStateOp>) {
                if (auto it = m_nodesById.find(payload.nodeId); it != m_nodesById.end()) {
                    it->controlState = payload.state;
                    if (const auto txt = payload.state.textValue(); txt.has_value()) {
                        it->attributes.insert(QStringLiteral("value"), *txt);
                    } else if (const auto b = payload.state.boolValue(); b.has_value()) {
                        it->attributes.insert(QStringLiteral("checked"), *b ? QStringLiteral("true") : QStringLiteral("false"));
                    } else if (const auto num = payload.state.numberValue(); num.has_value() && std::isfinite(*num)) {
                        it->attributes.insert(QStringLiteral("value"), QString::number(*num));
                    } else if (const auto sel = payload.state.selectionValue(); sel.has_value() && !sel->selectedValues.isEmpty()) {
                        it->attributes.insert(QStringLiteral("selection"), sel->selectedValues.first());
                        it->attributes.insert(QStringLiteral("value"), sel->selectedValues.first());
                    } else if (const auto dt = payload.state.dateValue(); dt.has_value()) {
                        it->attributes.insert(QStringLiteral("value"), *dt);
                    } else if (const auto col = payload.state.colorValue(); col.has_value()) {
                        it->attributes.insert(QStringLiteral("value"), *col);
                    }
                }
            } else if constexpr (std::is_same_v<T, SetFocusOp>) {
                m_focusedNodeId = payload.nodeId;
            } else if constexpr (std::is_same_v<T, SetInteractionStatesOp>) {
                if (auto it = m_nodesById.find(payload.nodeId); it != m_nodesById.end()) {
                    it->interactionStates = payload.states;
                }
            } else if constexpr (std::is_same_v<T, ScrollToOp>) {
                FyreScrollCommand cmd;
                cmd.sequence = ++m_scrollSeq;
                cmd.kind = FyreScrollCommand::Kind::ScrollTo;
                cmd.nodeId = payload.nodeId;
                cmd.x = std::isfinite(payload.x) ? payload.x : 0.0;
                cmd.y = std::isfinite(payload.y) ? payload.y : 0.0;
                cmd.animated = payload.animated;
                m_scrollCommands.append(cmd);
            } else if constexpr (std::is_same_v<T, ScrollIntoViewOp>) {
                FyreScrollCommand cmd;
                cmd.sequence = ++m_scrollSeq;
                cmd.kind = FyreScrollCommand::Kind::ScrollIntoView;
                cmd.nodeId = payload.nodeId;
                cmd.anchor = payload.anchor;
                cmd.animated = payload.animated;
                m_scrollCommands.append(cmd);
            } else if constexpr (std::is_same_v<T, SetResolvedStylesOp>) {
                if (auto it = m_nodesById.find(payload.nodeId); it != m_nodesById.end()) {
                    it->styleIds.clear();
                    it->hasInternedStyles = true;
                    if (payload.statements.has_value()) {
                        it->styleStatements = *payload.statements;
                    } else {
                        it->styleStatements.clear();
                        it->resolvedStyle = FyreQtStyle{};
                    }
                }
            }
        });
    }

    Q_UNUSED(sawReplaceRoot);
    m_commitDiagnostics = commit.diagnostics;
    m_commitDiagnostics.append(opDiagnostics);

    revalidateLiveTreeDiagnostics();
    return topologyChanged;
}

void FyreStore::revalidateLiveTreeDiagnostics() {
    m_diagnostics = m_commitDiagnostics;
    m_diagnostics.append(m_runtimeDiagnostics);

    FyreElementRegistry* registry = elementRegistry();

    // Deterministic iterative pre-order traversal starting from root (safe for deep trees!)
    QVector<NodeId> order;
    order.reserve(m_nodesById.size());
    QSet<NodeId> visited;

    auto walkIterative = [&](NodeId startId) {
        QVector<NodeId> stack;
        stack.append(startId);
        while (!stack.isEmpty()) {
            const NodeId id = stack.back();
            stack.pop_back();
            if (visited.contains(id)) {
                continue;
            }
            const auto it = m_nodesById.constFind(id);
            if (it == m_nodesById.cend()) {
                continue;
            }
            visited.insert(id);
            order.append(id);
            for (qsizetype i = it->children.size(); i > 0; --i) {
                stack.append(it->children[i - 1]);
            }
        }
    };

    if (m_rootId.has_value()) {
        walkIterative(*m_rootId);
    }

    QVector<NodeId> detachedIds;
    for (auto it = m_nodesById.cbegin(); it != m_nodesById.cend(); ++it) {
        if (!visited.contains(it.key())) {
            detachedIds.append(it.key());
        }
    }
    std::sort(detachedIds.begin(), detachedIds.end());
    for (NodeId id : detachedIds) {
        walkIterative(id);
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
            node.canonicalTag = registry->resolveCanonicalTag(node.tag, &casingTypo, &unknown);
            node.unknownTag = unknown;

            ElementModifierCategory modCat = ElementModifierCategory::Generic;
            if (const auto desc = registry->lookup(node.canonicalTag); desc.has_value() && !unknown) {
                node.builtInKind = desc->builtInKind;
                node.qmlUrl = desc->qmlUrl.toString();
                node.isBlockElement = desc->isBlockElement;
                node.isTextWrapping = desc->isTextWrapping;
                modCat = desc->modifierCategory;
            } else {
                node.builtInKind.clear();
                node.qmlUrl.clear();
                node.isBlockElement = true;
                node.isTextWrapping = false;
            }

            if (casingTypo) {
                const Diagnostic d{
                    DiagnosticSeverity::Warning,
                    QString(DiagnosticCodes::kCasingTypo),
                    QStringLiteral("Tag '<%1>' has non-canonical casing. Did you mean '<%2>'?")
                        .arg(node.tag, node.canonicalTag),
                    node.id,
                };
                m_diagnostics.append(d);
                FyreDiagnostics::shared().emitDiagnostic(d);
            } else if (unknown) {
                const Diagnostic d{
                    DiagnosticSeverity::Warning,
                    QString(DiagnosticCodes::kUnknownTag),
                    QStringLiteral("Unregistered Qt Quick VML tag '<%1>' isolated safely.").arg(node.tag),
                    node.id,
                };
                m_diagnostics.append(d);
                FyreDiagnostics::shared().emitDiagnostic(d);
            }

            sanitizeNodeAttributes(node, m_diagnostics);

            if (node.hasInternedStyles) {
                node.resolvedStyle = FyreQtStyleParser::resolveStyle(
                    node.styleStatements,
                    node.id,
                    &m_diagnostics,
                    modCat,
                    &node.attributes);
            } else if (const auto styleIt = node.attributes.constFind(QStringLiteral("style"));
                       styleIt != node.attributes.cend() && !styleIt.value().trimmed().isEmpty()) {
                node.resolvedStyle = FyreQtStyleParser::resolveStyleString(
                    styleIt.value(),
                    node.id,
                    &m_diagnostics,
                    modCat,
                    &node.attributes);
            } else {
                node.resolvedStyle = FyreQtStyle{};
            }
        } else {
            node.canonicalTag.clear();
            node.builtInKind.clear();
            node.qmlUrl.clear();
            node.isBlockElement = false;
            node.isTextWrapping = true;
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
    } else if (const auto titleIt = node.attributes.constFind(QStringLiteral("title"));
               titleIt != node.attributes.cend()
               && (node.canonicalTag == QLatin1StringView("Label")
                   || node.canonicalTag == QLatin1StringView("Button")
                   || node.canonicalTag == QLatin1StringView("NavigationLink")
                   || node.canonicalTag == QLatin1StringView("Menu"))) {
        baseText = titleIt.value();
    } else {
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
    const int reqWeight = n->resolvedStyle.fontWeight > 0 ? n->resolvedStyle.fontWeight : 400;
    const QString reqStyle = n->resolvedStyle.fontItalic.value_or(false)
        ? QStringLiteral("italic")
        : QStringLiteral("normal");
    if (fontRegistry != nullptr && !n->resolvedStyle.fontFamily.isEmpty()) {
        resolvedFontFamily = fontRegistry->resolveFamily(n->resolvedStyle.fontFamily, reqWeight, reqStyle);
    } else if (fontRegistry != nullptr && n->attributes.contains(QStringLiteral("fontFamily"))) {
        resolvedFontFamily = fontRegistry->resolveFamily(n->attributes.value(QStringLiteral("fontFamily")), reqWeight, reqStyle);
    }

    // WAI-ARIA metadata resolution from explicit attributes + ElementDefinitionSpec defaultAriaRole
    QString defaultAriaRole;
    if (const auto desc = elementRegistry()->lookup(n->canonicalTag); desc.has_value()) {
        defaultAriaRole = desc->spec.defaultAriaRole;
    }
    const QString ariaRole = n->attributes.value(QStringLiteral("role"), defaultAriaRole);
    const QString displayText = computeDisplayText(*n, ctx);
    const QString ariaLabel = n->attributes.value(
        QStringLiteral("aria-label"),
        n->attributes.value(QStringLiteral("alt"), displayText));
    const QVariantMap ariaMap{
        {QStringLiteral("role"), ariaRole},
        {QStringLiteral("label"), ariaLabel},
        {QStringLiteral("description"), n->attributes.value(QStringLiteral("aria-description"))},
        {QStringLiteral("live"), n->attributes.value(QStringLiteral("aria-live"))},
        {QStringLiteral("hidden"), n->attributes.value(QStringLiteral("aria-hidden")).compare(QLatin1StringView("true"), Qt::CaseInsensitive) == 0},
        {QStringLiteral("disabled"),
         n->attributes.value(QStringLiteral("aria-disabled")).compare(QLatin1StringView("true"), Qt::CaseInsensitive) == 0
             || n->attributes.value(QStringLiteral("disabled")).compare(QLatin1StringView("true"), Qt::CaseInsensitive) == 0},
        {QStringLiteral("checked"),
         n->attributes.value(QStringLiteral("aria-checked")).compare(QLatin1StringView("true"), Qt::CaseInsensitive) == 0
             || n->attributes.value(QStringLiteral("checked")).compare(QLatin1StringView("true"), Qt::CaseInsensitive) == 0},
        {QStringLiteral("expanded"),
         n->attributes.value(QStringLiteral("aria-expanded")).compare(QLatin1StringView("true"), Qt::CaseInsensitive) == 0
             || n->attributes.value(QStringLiteral("expanded")).compare(QLatin1StringView("true"), Qt::CaseInsensitive) == 0
             || n->attributes.value(QStringLiteral("isExpanded")).compare(QLatin1StringView("true"), Qt::CaseInsensitive) == 0},
    };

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
    out.insert(QStringLiteral("builtInKind"), n->builtInKind);
    out.insert(QStringLiteral("qmlUrl"), n->qmlUrl);
    out.insert(QStringLiteral("isBlockElement"), n->isBlockElement);
    out.insert(QStringLiteral("isTextWrapping"), n->isTextWrapping);
    out.insert(QStringLiteral("unknownTag"), n->unknownTag);
    out.insert(QStringLiteral("templateSlot"), n->attributes.value(QStringLiteral("template")));
    out.insert(QStringLiteral("text"), n->text);
    out.insert(QStringLiteral("displayText"), displayText);
    out.insert(QStringLiteral("attrs"), attrsMap);
    out.insert(QStringLiteral("style"), n->resolvedStyle.toVariantMap(resolvedFontFamily));
    out.insert(QStringLiteral("aria"), ariaMap);
    out.insert(QStringLiteral("interactionStates"), static_cast<uint>(n->interactionStates));
    out.insert(QStringLiteral("isFocused"), m_focusedNodeId.has_value() && *m_focusedNodeId == n->id);
    if (n->controlState.has_value()) {
        out.insert(QStringLiteral("controlState"), n->controlState->toVariantMap());
    }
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

QVariantMap FyreStore::createFrozenSnapshot(
    const LifecycleContext& ctx,
    const FyreFontRegistry* fontRegistry) const {
    QVariantMap snap = serializeRoot(ctx, fontRegistry);
    snap.insert(QStringLiteral("isFrozenSnapshot"), true);
    return snap;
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
