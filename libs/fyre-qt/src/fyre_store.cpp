#include "fyre/qt/fyre_store.h"

#include "fyre/qt/fyre_diagnostics.h"
#include "fyre/qt/fyre_image_loader.h"

#include <fyre/bridge/url_sanitizer.hpp>

#include <QLocale>
#include <QSet>
#include <QUrl>

#include <algorithm>
#include <cmath>

namespace fyre::qt {

namespace {

using fyre::bridge::CommitApplyResult;
using fyre::bridge::ControlState;
using fyre::bridge::ControlStateSchema;
using fyre::bridge::kInvalidNodeId;
using fyre::bridge::NodeId;
using fyre::bridge::NodeKind;
using fyre::bridge::RenderCommit;
using fyre::bridge::RenderOp;
using fyre::bridge::ScrollAnchor;
using fyre::bridge::SubtreeNode;
using fyre::bridge::UrlContext;

QString scrollAnchorToWireString(ScrollAnchor anchor) {
    switch (anchor) {
    case ScrollAnchor::Top: return QStringLiteral("top");
    case ScrollAnchor::Center: return QStringLiteral("center");
    case ScrollAnchor::Bottom: return QStringLiteral("bottom");
    case ScrollAnchor::Leading: return QStringLiteral("leading");
    case ScrollAnchor::Trailing: return QStringLiteral("trailing");
    case ScrollAnchor::Nearest: return QStringLiteral("nearest");
    }
    return QStringLiteral("nearest");
}

QString nodeKindToWireString(NodeKind kind) {
    return kind == NodeKind::Text ? QStringLiteral("text") : QStringLiteral("element");
}

QVariantMap controlStateToVariantMap(const ControlState& cs) {
    QVariantMap m;
    switch (cs.tag) {
    case ControlStateSchema::None:
        return {};
    case ControlStateSchema::Text:
        m.insert(QStringLiteral("tag"), QStringLiteral("text"));
        m.insert(QStringLiteral("text"), toQString(cs.textValue));
        if (cs.selectionStart.has_value()) {
            m.insert(QStringLiteral("selectionStart"), *cs.selectionStart);
        }
        if (cs.selectionEnd.has_value()) {
            m.insert(QStringLiteral("selectionEnd"), *cs.selectionEnd);
        }
        break;
    case ControlStateSchema::Checked:
        m.insert(QStringLiteral("tag"), QStringLiteral("checked"));
        m.insert(QStringLiteral("checked"), cs.checkedValue);
        break;
    case ControlStateSchema::Selection: {
        m.insert(QStringLiteral("tag"), QStringLiteral("selection"));
        QStringList vals;
        vals.reserve(static_cast<qsizetype>(cs.listValues.size()));
        for (const auto& s : cs.listValues) {
            vals.append(toQString(s));
        }
        m.insert(QStringLiteral("values"), vals);
        m.insert(QStringLiteral("selected"), vals.isEmpty() ? QString{} : vals.first());
        break;
    }
    case ControlStateSchema::Numeric:
        m.insert(QStringLiteral("tag"), QStringLiteral("numeric"));
        m.insert(QStringLiteral("value"), std::isfinite(cs.numericValue) ? cs.numericValue : 0.0);
        if (cs.numericMin.has_value() && std::isfinite(*cs.numericMin)) {
            m.insert(QStringLiteral("min"), *cs.numericMin);
        }
        if (cs.numericMax.has_value() && std::isfinite(*cs.numericMax)) {
            m.insert(QStringLiteral("max"), *cs.numericMax);
        }
        if (cs.numericStep.has_value() && std::isfinite(*cs.numericStep)) {
            m.insert(QStringLiteral("step"), *cs.numericStep);
        }
        break;
    case ControlStateSchema::Date:
        m.insert(QStringLiteral("tag"), QStringLiteral("date"));
        m.insert(QStringLiteral("date"), toQString(cs.textValue));
        break;
    case ControlStateSchema::MultiDate: {
        m.insert(QStringLiteral("tag"), QStringLiteral("multiDate"));
        QStringList vals;
        vals.reserve(static_cast<qsizetype>(cs.listValues.size()));
        for (const auto& s : cs.listValues) {
            vals.append(toQString(s));
        }
        m.insert(QStringLiteral("dates"), vals);
        break;
    }
    case ControlStateSchema::Color:
        m.insert(QStringLiteral("tag"), QStringLiteral("color"));
        m.insert(QStringLiteral("color"), toQString(cs.textValue));
        break;
    }
    return m;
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
    fyre::bridge::LifecycleContextValues bridgeCtx;
    if (!ctx.errorMessage.isEmpty()) {
        bridgeCtx.errorMessage = toStdString(ctx.errorMessage);
    }
    if (ctx.statusCode > 0) {
        bridgeCtx.statusCode = ctx.statusCode;
    }
    if (!ctx.failedURL.isEmpty()) {
        bridgeCtx.failedUrl = toStdString(ctx.failedURL);
    }
    const QString key = contextKey.trimmed().toString();
    if (key == QLatin1StringView("errorMessage")) {
        return toQString(fyre::bridge::LifecycleTemplateStore::resolveContextText(
            "errorMessage", "Unexpected error.", bridgeCtx));
    }
    if (key == QLatin1StringView("statusCode")) {
        return toQString(fyre::bridge::LifecycleTemplateStore::resolveContextText(
            "statusCode", "0", bridgeCtx));
    }
    if (key == QLatin1StringView("failedURL")) {
        return toQString(fyre::bridge::LifecycleTemplateStore::resolveContextText(
            "failedURL", "/", bridgeCtx));
    }
    return {};
}

bool isSafeUrlAttributeForNode(const FyreNode& node, const QString& attrKey, const QString& rawValue) {
    const QString trimmed = rawValue.trimmed();
    if (trimmed.isEmpty()) {
        return true;
    }

    if (node.canonicalTag == QLatin1StringView("Image")
        || node.canonicalTag == QLatin1StringView("AsyncImage")) {
        return FyreImageLoader::isAllowedImageUrl(trimmed);
    }

    if (node.canonicalTag == QLatin1StringView("FontFace") && attrKey == QLatin1StringView("src")) {
        return FyreFontRegistry::isAllowedFontSourceUrl(trimmed);
    }

    if (node.canonicalTag == QLatin1StringView("Link")
        || node.canonicalTag == QLatin1StringView("NavigationLink")) {
        return fyre::bridge::sanitizeUrl(toStdString(trimmed), UrlContext::Link).has_value();
    }

    return fyre::bridge::sanitizeUrl(toStdString(trimmed), UrlContext::Navigation).has_value();
}

} // namespace

// ============================================================================
// FyreScrollCommand
// ============================================================================

QVariantMap FyreScrollCommand::toVariantMap() const {
    return QVariantMap{
        {QStringLiteral("sequence"), QVariant::fromValue(static_cast<qulonglong>(sequence))},
        {QStringLiteral("kind"), kind == Kind::ScrollTo ? QStringLiteral("scrollTo") : QStringLiteral("scrollIntoView")},
        {QStringLiteral("nodeId"), nodeIdToString(nodeId)},
        {QStringLiteral("x"), x},
        {QStringLiteral("y"), y},
        {QStringLiteral("anchor"), scrollAnchorToWireString(anchor)},
        {QStringLiteral("animated"), animated},
    };
}

// ============================================================================
// FyreChildListModel
// ============================================================================

FyreChildListModel::FyreChildListModel(QObject* parent)
    : QAbstractListModel(parent) {}

int FyreChildListModel::rowCount(const QModelIndex& parent) const {
    if (parent.isValid()) {
        return 0;
    }
    return static_cast<int>(m_childIds.size());
}

QVariant FyreChildListModel::data(const QModelIndex& index, int role) const {
    if (!index.isValid() || index.row() < 0 || index.row() >= m_childIds.size()) {
        return {};
    }
    if (role == NodeIdRole || role == Qt::DisplayRole) {
        return nodeIdToString(m_childIds[index.row()]);
    }
    if (role == IsStaticRole) {
        return false;
    }
    if (role == StaticIdxRole) {
        return -1;
    }
    return {};
}

QHash<int, QByteArray> FyreChildListModel::roleNames() const {
    return {
        {NodeIdRole, QByteArrayLiteral("childNodeId")},
        {IsStaticRole, QByteArrayLiteral("isStatic")},
        {StaticIdxRole, QByteArrayLiteral("staticIdx")},
    };
}

QString FyreChildListModel::idAt(int index) const {
    if (index < 0 || index >= m_childIds.size()) {
        return {};
    }
    return nodeIdToString(m_childIds[index]);
}

void FyreChildListModel::syncChildren(const QVector<NodeId>& nextIds) {
    if (m_childIds == nextIds) {
        return;
    }

    const qsizetype oldN = m_childIds.size();
    const qsizetype newN = nextIds.size();

    // Common prefix
    qsizetype prefix = 0;
    while (prefix < oldN && prefix < newN && m_childIds[prefix] == nextIds[prefix]) {
        ++prefix;
    }

    // Common suffix
    qsizetype oldEnd = oldN;
    qsizetype newEnd = newN;
    while (oldEnd > prefix && newEnd > prefix && m_childIds[oldEnd - 1] == nextIds[newEnd - 1]) {
        --oldEnd;
        --newEnd;
    }

    const qsizetype removeCount = oldEnd - prefix;
    const qsizetype insertCount = newEnd - prefix;

    if (removeCount == 0 && insertCount > 0) {
        beginInsertRows(QModelIndex(), static_cast<int>(prefix), static_cast<int>(prefix + insertCount - 1));
        m_childIds = nextIds;
        endInsertRows();
        emit countChanged();
        return;
    }

    if (insertCount == 0 && removeCount > 0) {
        beginRemoveRows(QModelIndex(), static_cast<int>(prefix), static_cast<int>(prefix + removeCount - 1));
        m_childIds = nextIds;
        endRemoveRows();
        emit countChanged();
        return;
    }

    if (removeCount == insertCount && removeCount <= 8) {
        for (qsizetype i = prefix; i < oldEnd; ++i) {
            m_childIds[i] = nextIds[i];
        }
        emit dataChanged(index(static_cast<int>(prefix)), index(static_cast<int>(oldEnd - 1)), {NodeIdRole});
        return;
    }

    beginResetModel();
    m_childIds = nextIds;
    endResetModel();
    emit countChanged();
}

void FyreChildListModel::clear() {
    if (m_childIds.isEmpty()) {
        return;
    }
    beginResetModel();
    m_childIds.clear();
    endResetModel();
    emit countChanged();
}

// ============================================================================
// FyreNodeProxy
// ============================================================================

FyreNodeProxy::FyreNodeProxy(
    NodeId id,
    DataResolver resolver,
    QObject* parent)
    : QObject(parent)
    , m_nodeId(id)
    , m_nodeIdStr(nodeIdToString(id))
    , m_resolver(std::move(resolver))
    , m_childrenModel(new FyreChildListModel(this)) {}

QVariantMap FyreNodeProxy::data() const {
    if (m_dataDirty) {
        m_cachedData = m_resolver ? m_resolver(m_nodeId) : QVariantMap{};
        m_dataDirty = false;
    }
    return m_cachedData;
}

void FyreNodeProxy::syncChildren(const QVector<NodeId>& childIds) {
    m_childrenModel->syncChildren(childIds);
}

void FyreNodeProxy::invalidate() {
    m_dataDirty = true;
    ++m_revision;
    emit dataChanged();
}

// ============================================================================
// FyreStore
// ============================================================================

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

void FyreStore::clear(fyre::bridge::GeometrySnapshot* geometry) {
    m_bridgeStore.clear(geometry);
    m_nodesById.clear();
    m_nodeDiagnostics.clear();
    m_runtimeDiagnostics.clear();
    m_diagnostics.clear();
    m_scrollCommands.clear();
    m_title.clear();
}

void FyreStore::shrinkIfNeeded() {
    m_bridgeStore.shrinkIfNeeded();
    m_nodesById.squeeze();
    m_nodeDiagnostics.squeeze();
    m_scrollCommands.squeeze();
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

uint64_t FyreStore::recordLocalControlEdit(NodeId nodeId, ControlState draftState) {
    const uint64_t rev = m_bridgeStore.recordLocalControlEdit(nodeId, std::move(draftState));
    if (rev != 0) {
        if (auto it = m_nodesById.find(nodeId); it != m_nodesById.end()) {
            if (const auto* bn = m_bridgeStore.findNode(nodeId)) {
                it->controlState = bn->displayedControlState();
            }
        }
    }
    return rev;
}

void FyreStore::setImeComposing(NodeId nodeId, bool composing) noexcept {
    m_bridgeStore.setImeComposing(nodeId, composing);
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

    const bool valueIsNumericControl =
        node.canonicalTag == QLatin1StringView("Slider")
        || node.canonicalTag == QLatin1StringView("SpinBox")
        || node.canonicalTag == QLatin1StringView("Stepper")
        || node.canonicalTag == QLatin1StringView("ProgressBar")
        || node.canonicalTag == QLatin1StringView("Gauge")
        || node.canonicalTag == QLatin1StringView("AnimatedCounter");

    for (const QString& key : kNonNegativeAttrs) {
        if ((key == QLatin1StringView("step") || key == QLatin1StringView("stepSize")) && !valueIsNumericControl) {
            continue;
        }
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
        if (it == node.attributes.end() || it->trimmed().isEmpty()) {
            continue;
        }
        if (!isSafeUrlAttributeForNode(node, key, *it)) {
            const Diagnostic d{
                DiagnosticSeverity::Warning,
                QString(DiagnosticCodes::kAttributeSanitized),
                QStringLiteral("Blocked unsafe URL in attribute %1=\"%2\" on <%3>.")
                    .arg(key, *it, node.tag),
                node.id,
            };
            outDiagnostics.append(d);
            FyreDiagnostics::shared().emitDiagnostic(d);
            *it = QString{};
        }
    }
}

void FyreStore::deriveNodeFromBridge(NodeId id) {
    const fyre::bridge::FyreNode* bn = m_bridgeStore.findNode(id);
    if (bn == nullptr) {
        m_nodesById.remove(id);
        m_nodeDiagnostics.remove(id);
        return;
    }

    FyreNode node;
    node.id = bn->id;
    node.parentId = bn->parentId;
    node.kind = bn->kind;
    node.tag = toQString(bn->tagName);
    node.text = toQString(bn->textValue);
    node.controlState = bn->displayedControlState();
    node.interactionStates = bn->interactionStates;
    node.children.reserve(static_cast<qsizetype>(bn->childIds.size()));
    for (NodeId cid : bn->childIds) {
        node.children.append(cid);
    }
    for (const auto& [k, v] : bn->attributes) {
        node.attributes.insert(toQString(k), toQString(v));
    }

    QVector<Diagnostic> localDiags;
    FyreElementRegistry* registry = elementRegistry();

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
            localDiags.append(d);
            FyreDiagnostics::shared().emitDiagnostic(d);
        } else if (unknown) {
            const Diagnostic d{
                DiagnosticSeverity::Warning,
                QString(DiagnosticCodes::kUnknownTag),
                QStringLiteral("Unregistered Qt Quick VML tag '<%1>' isolated safely.").arg(node.tag),
                node.id,
            };
            localDiags.append(d);
            FyreDiagnostics::shared().emitDiagnostic(d);
        }

        sanitizeNodeAttributes(node, localDiags);

        if (bn->resolvedStyleStatements.has_value()) {
            node.hasResolvedStyles = true;
            node.styleStatements.reserve(static_cast<qsizetype>(bn->resolvedStyleStatements->size()));
            for (const auto& st : *bn->resolvedStyleStatements) {
                node.styleStatements.append(toQString(st));
            }
            node.resolvedStyle = FyreQtStyleParser::resolveStyle(
                node.styleStatements,
                node.id,
                &localDiags,
                modCat,
                &node.attributes);
        } else if (const auto styleIt = node.attributes.constFind(QStringLiteral("style"));
                   styleIt != node.attributes.cend() && !styleIt.value().trimmed().isEmpty()) {
            node.resolvedStyle = FyreQtStyleParser::resolveStyleString(
                styleIt.value(),
                node.id,
                &localDiags,
                modCat,
                &node.attributes);
        } else {
            node.resolvedStyle = FyreQtStyle{};
        }
    } else {
        node.isBlockElement = false;
        node.isTextWrapping = true;
        node.unknownTag = false;
    }

    if (localDiags.isEmpty()) {
        m_nodeDiagnostics.remove(id);
    } else {
        m_nodeDiagnostics.insert(id, std::move(localDiags));
    }
    m_nodesById.insert(id, std::move(node));
}

void FyreStore::rebuildAllDerivedNodes() {
    m_nodesById.clear();
    m_nodeDiagnostics.clear();
    m_nodesById.reserve(static_cast<qsizetype>(m_bridgeStore.nodeCount()));

    // Iterative pre-order walk from root (safe for 2,000+ deep trees)
    QSet<NodeId> visited;
    auto walk = [&](NodeId startId) {
        QVector<NodeId> stack;
        stack.append(startId);
        while (!stack.isEmpty()) {
            const NodeId id = stack.back();
            stack.pop_back();
            if (visited.contains(id)) {
                continue;
            }
            const auto* bn = m_bridgeStore.findNode(id);
            if (bn == nullptr) {
                continue;
            }
            visited.insert(id);
            deriveNodeFromBridge(id);
            for (size_t i = bn->childIds.size(); i > 0; --i) {
                stack.append(bn->childIds[i - 1]);
            }
        }
    };

    if (m_bridgeStore.rootId().has_value()) {
        walk(*m_bridgeStore.rootId());
    }
    for (const auto& [id, _] : m_bridgeStore.nodes()) {
        if (!visited.contains(id)) {
            walk(id);
        }
    }
}

void FyreStore::rebuildAggregatedDiagnostics() {
    m_diagnostics.clear();
    m_diagnostics.append(m_runtimeDiagnostics);
    for (auto it = m_nodeDiagnostics.cbegin(); it != m_nodeDiagnostics.cend(); ++it) {
        m_diagnostics.append(it.value());
    }
}

FyreStoreApplyResult FyreStore::applyCommit(
    const RenderCommit& commit,
    fyre::bridge::GeometrySnapshot* geometry,
    bool reducedMotion) {
    FyreStoreApplyResult out;
    const auto prevFocus = m_bridgeStore.focusedNodeId();

    out.bridgeResult = m_bridgeStore.applyCommit(commit, geometry, reducedMotion);

    if (!out.bridgeResult.diagnosticCode.empty()) {
        const Diagnostic d{
            DiagnosticSeverity::Warning,
            toQString(out.bridgeResult.diagnosticCode),
            toQString(out.bridgeResult.diagnosticMessage),
            std::nullopt,
        };
        m_runtimeDiagnostics.append(d);
        FyreDiagnostics::shared().emitDiagnostic(d);
    }

    if (!out.bridgeResult.applied) {
        rebuildAggregatedDiagnostics();
        return out;
    }

    // Record scroll commands
    for (const auto& sr : out.bridgeResult.scrollRequests) {
        FyreScrollCommand cmd;
        cmd.sequence = ++m_scrollSeq;
        cmd.kind = sr.isIntoView ? FyreScrollCommand::Kind::ScrollIntoView : FyreScrollCommand::Kind::ScrollTo;
        cmd.nodeId = sr.nodeId;
        cmd.x = std::isfinite(sr.x) ? sr.x : 0.0;
        cmd.y = std::isfinite(sr.y) ? sr.y : 0.0;
        cmd.anchor = sr.anchor;
        cmd.animated = sr.animated;
        m_scrollCommands.append(cmd);
    }

    if (out.bridgeResult.documentReset) {
        m_runtimeDiagnostics.clear();
        if (!out.bridgeResult.diagnosticCode.empty()) {
            m_runtimeDiagnostics.append(Diagnostic{
                DiagnosticSeverity::Warning,
                toQString(out.bridgeResult.diagnosticCode),
                toQString(out.bridgeResult.diagnosticMessage),
                std::nullopt,
            });
        }
        rebuildAllDerivedNodes();
        rebuildAggregatedDiagnostics();
        return out;
    }

    // O(changed_nodes) incremental derivation!
    QSet<NodeId> toRederive;
    QSet<NodeId> affected;
    QSet<NodeId> childListsChanged;

    for (NodeId rid : out.bridgeResult.removedNodes) {
        if (const auto it = m_nodesById.constFind(rid); it != m_nodesById.cend() && it->parentId != kInvalidNodeId) {
            if (m_bridgeStore.findNode(it->parentId) != nullptr) {
                toRederive.insert(it->parentId);
                affected.insert(it->parentId);
                childListsChanged.insert(it->parentId);
            }
        }
        m_nodesById.remove(rid);
        m_nodeDiagnostics.remove(rid);
    }

    for (NodeId iid : out.bridgeResult.insertedNodes) {
        toRederive.insert(iid);
        affected.insert(iid);
        if (const auto* bn = m_bridgeStore.findNode(iid); bn != nullptr && bn->parentId != kInvalidNodeId) {
            toRederive.insert(bn->parentId);
            affected.insert(bn->parentId);
            childListsChanged.insert(bn->parentId);
        }
    }

    for (NodeId uid : out.bridgeResult.updatedNodes) {
        toRederive.insert(uid);
        affected.insert(uid);
        if (const auto* bn = m_bridgeStore.findNode(uid)) {
            // If childIds changed on this node, mark its child list changed
            if (const auto oldIt = m_nodesById.constFind(uid); oldIt != m_nodesById.cend()) {
                if (static_cast<size_t>(oldIt->children.size()) != bn->childIds.size()) {
                    childListsChanged.insert(uid);
                } else {
                    for (size_t i = 0; i < bn->childIds.size(); ++i) {
                        if (oldIt->children[static_cast<qsizetype>(i)] != bn->childIds[i]) {
                            childListsChanged.insert(uid);
                            break;
                        }
                    }
                }
            } else {
                childListsChanged.insert(uid);
            }
            // If a Text node changed, also notify its parent Element so parent displayText re-renders!
            if (bn->kind == NodeKind::Text && bn->parentId != kInvalidNodeId) {
                affected.insert(bn->parentId);
            }
        }
    }

    if (out.bridgeResult.focusChanged) {
        if (prevFocus.has_value() && m_bridgeStore.findNode(*prevFocus) != nullptr) {
            affected.insert(*prevFocus);
        }
        if (m_bridgeStore.focusedNodeId().has_value()) {
            affected.insert(*m_bridgeStore.focusedNodeId());
        }
    }

    for (NodeId id : toRederive) {
        deriveNodeFromBridge(id);
    }

    out.affectedNodes.reserve(affected.size());
    for (NodeId id : affected) {
        out.affectedNodes.append(id);
    }
    out.childListChangedNodes.reserve(childListsChanged.size());
    for (NodeId id : childListsChanged) {
        out.childListChangedNodes.append(id);
    }

    rebuildAggregatedDiagnostics();
    return out;
}

const FyreNode* FyreStore::node(NodeId id) const {
    const auto it = m_nodesById.constFind(id);
    return it == m_nodesById.cend() ? nullptr : &it.value();
}

const FyreNode* FyreStore::findByElementId(QStringView htmlId) const {
    const auto* bn = m_bridgeStore.findByAttrId(toStdString(htmlId.toString()));
    return bn != nullptr ? node(bn->id) : nullptr;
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

    QString defaultAriaRole;
    if (const auto desc = elementRegistry()->lookup(n->canonicalTag); desc.has_value()) {
        defaultAriaRole = toQString(desc->spec.defaultAriaRole);
    }
    const QString ariaRole = n->attributes.value(QStringLiteral("role"), defaultAriaRole);
    const QString displayText = computeDisplayText(*n, ctx);
    const QString ariaLabel = n->attributes.value(
        QStringLiteral("aria-label"),
        n->attributes.value(QStringLiteral("alt"), displayText));
    const bool checkedAria =
        (n->controlState.tag == ControlStateSchema::Checked && n->controlState.checkedValue)
        || n->attributes.value(QStringLiteral("aria-checked")).compare(QLatin1StringView("true"), Qt::CaseInsensitive) == 0
        || n->attributes.value(QStringLiteral("checked")).compare(QLatin1StringView("true"), Qt::CaseInsensitive) == 0;
    const QVariantMap ariaMap{
        {QStringLiteral("role"), ariaRole},
        {QStringLiteral("label"), ariaLabel},
        {QStringLiteral("description"), n->attributes.value(QStringLiteral("aria-description"))},
        {QStringLiteral("live"), n->attributes.value(QStringLiteral("aria-live"))},
        {QStringLiteral("hidden"), n->attributes.value(QStringLiteral("aria-hidden")).compare(QLatin1StringView("true"), Qt::CaseInsensitive) == 0},
        {QStringLiteral("disabled"),
         n->attributes.value(QStringLiteral("aria-disabled")).compare(QLatin1StringView("true"), Qt::CaseInsensitive) == 0
             || n->attributes.value(QStringLiteral("disabled")).compare(QLatin1StringView("true"), Qt::CaseInsensitive) == 0},
        {QStringLiteral("checked"), checkedAria},
        {QStringLiteral("expanded"),
         n->attributes.value(QStringLiteral("aria-expanded")).compare(QLatin1StringView("true"), Qt::CaseInsensitive) == 0
             || n->attributes.value(QStringLiteral("expanded")).compare(QLatin1StringView("true"), Qt::CaseInsensitive) == 0
             || n->attributes.value(QStringLiteral("isExpanded")).compare(QLatin1StringView("true"), Qt::CaseInsensitive) == 0},
    };

    QStringList childIds;
    QVariantList childrenList;
    childIds.reserve(n->children.size());
    if (includeChildrenRecursive) {
        childrenList.reserve(n->children.size());
    }
    for (NodeId cid : n->children) {
        childIds.append(nodeIdToString(cid));
        if (includeChildrenRecursive) {
            childrenList.append(serializeNode(cid, ctx, fontRegistry, true));
        }
    }

    QVariantMap out;
    // Lossless 64-bit decimal string ID (NEVER JS Number!)
    out.insert(QStringLiteral("id"), nodeIdToString(n->id));
    out.insert(QStringLiteral("kind"), nodeKindToWireString(n->kind));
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
    out.insert(QStringLiteral("isFocused"), focusedNodeId().has_value() && *focusedNodeId() == n->id);
    if (n->controlState.tag != ControlStateSchema::None) {
        out.insert(QStringLiteral("controlState"), controlStateToVariantMap(n->controlState));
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
    if (!rootId().has_value()) {
        return {};
    }
    return serializeNode(*rootId(), ctx, fontRegistry, true);
}

QVariantMap FyreStore::createFrozenSnapshot(
    const LifecycleContext& ctx,
    const FyreFontRegistry* fontRegistry) const {
    QVariantMap snap = serializeRoot(ctx, fontRegistry);
    snap.insert(QStringLiteral("isFrozenSnapshot"), true);
    return snap;
}

QStringList FyreStore::childIdsStrings(NodeId id) const {
    const FyreNode* n = node(id);
    if (n == nullptr) {
        return {};
    }
    QStringList out;
    out.reserve(n->children.size());
    for (NodeId cid : n->children) {
        out.append(nodeIdToString(cid));
    }
    return out;
}

QVariantMap FyreStore::serializeSubtreeNode(
    const SubtreeNode& root,
    const LifecycleContext& ctx,
    const FyreFontRegistry* fontRegistry) {
    FyreStore temp;
    RenderCommit synthetic;
    synthetic.tabId = 1;
    synthetic.sequence = 1;
    synthetic.ops.push_back(RenderOp::resetDocument(root));
    (void)temp.applyCommit(synthetic);
    return temp.serializeRoot(ctx, fontRegistry);
}

} // namespace fyre::qt
