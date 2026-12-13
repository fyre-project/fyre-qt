#include "fyre/bridge/types.h"

#include <QRegularExpression>

namespace fyre::bridge {

QString toWireString(NodeKind kind) {
    switch (kind) {
    case NodeKind::Element:
        return QStringLiteral("element");
    case NodeKind::Text:
        return QStringLiteral("text");
    case NodeKind::Fragment:
        return QStringLiteral("fragment");
    }
    return QStringLiteral("element");
}

std::optional<QString> SubtreeNode::attribute(QStringView name) const {
    const auto it = attributes.find(name.toString());
    if (it == attributes.end()) {
        return std::nullopt;
    }
    return it.value();
}

QStringList SubtreeNode::classList() const {
    const auto cls = attribute(u"class");
    if (!cls.has_value() || cls->trimmed().isEmpty()) {
        return {};
    }
    static const QRegularExpression kWhitespace(QStringLiteral("\\s+"));
    return cls->trimmed().split(kWhitespace, Qt::SkipEmptyParts);
}

bool SubtreeNode::hasClass(QStringView className) const {
    const QString target = className.toString();
    const QStringList classes = classList();
    return classes.contains(target, Qt::CaseSensitive);
}

const SubtreeNode* SubtreeNode::findById(NodeId targetId) const {
    if (id == targetId) {
        return this;
    }
    for (const auto& child : children) {
        if (const SubtreeNode* found = child.findById(targetId)) {
            return found;
        }
    }
    return nullptr;
}

SubtreeNode* SubtreeNode::findById(NodeId targetId) {
    if (id == targetId) {
        return this;
    }
    for (auto& child : children) {
        if (SubtreeNode* found = child.findById(targetId)) {
            return found;
        }
    }
    return nullptr;
}

RenderOp::Kind RenderOp::kind() const {
    return static_cast<Kind>(payload.index());
}

RenderOp RenderOp::replaceRoot(SubtreeNode root) {
    return RenderOp{ReplaceRootOp{std::move(root)}};
}

RenderOp RenderOp::createNode(SubtreeNode node) {
    return RenderOp{CreateNodeOp{std::move(node)}};
}

RenderOp RenderOp::insertChild(NodeId parentId, NodeId childId, int index) {
    return RenderOp{InsertChildOp{parentId, childId, index, std::nullopt}};
}

RenderOp RenderOp::insertChild(NodeId parentId, SubtreeNode node, int index) {
    const NodeId childId = node.id;
    return RenderOp{InsertChildOp{parentId, childId, index, std::move(node)}};
}

RenderOp RenderOp::removeNode(NodeId nodeId) {
    return RenderOp{RemoveNodeOp{nodeId}};
}

RenderOp RenderOp::setAttribute(NodeId nodeId, QString name, QString value) {
    return RenderOp{SetAttributeOp{nodeId, std::move(name), std::move(value)}};
}

RenderOp RenderOp::removeAttribute(NodeId nodeId, QString name) {
    return RenderOp{RemoveAttributeOp{nodeId, std::move(name)}};
}

RenderOp RenderOp::setText(NodeId nodeId, QString text) {
    return RenderOp{SetTextOp{nodeId, std::move(text)}};
}

RenderOp RenderOp::setInternedStyles(NodeId nodeId, QVector<quint32> styleIds) {
    return RenderOp{SetInternedStylesOp{nodeId, std::move(styleIds)}};
}

RenderOp RenderOp::clearStyles(NodeId nodeId) {
    return RenderOp{ClearStylesOp{nodeId}};
}

QString toWireString(DiagnosticSeverity severity) {
    switch (severity) {
    case DiagnosticSeverity::Info:
        return QStringLiteral("info");
    case DiagnosticSeverity::Warning:
        return QStringLiteral("warning");
    case DiagnosticSeverity::Error:
        return QStringLiteral("error");
    }
    return QStringLiteral("info");
}

ControlState::Kind ControlState::kind() const {
    return static_cast<Kind>(value.index());
}

ControlState ControlState::fromText(QString text) {
    return ControlState{TextControlState{std::move(text)}};
}

ControlState ControlState::fromBool(bool val) {
    return ControlState{BoolControlState{val}};
}

ControlState ControlState::fromNumber(double val) {
    return ControlState{NumberControlState{val}};
}

ControlState ControlState::fromSelection(QStringList values, int selectedIndex) {
    return ControlState{SelectionControlState{std::move(values), selectedIndex}};
}

std::optional<QString> ControlState::textValue() const {
    if (const auto* s = std::get_if<TextControlState>(&value)) {
        return s->text;
    }
    return std::nullopt;
}

std::optional<bool> ControlState::boolValue() const {
    if (const auto* s = std::get_if<BoolControlState>(&value)) {
        return s->value;
    }
    return std::nullopt;
}

std::optional<double> ControlState::numberValue() const {
    if (const auto* s = std::get_if<NumberControlState>(&value)) {
        return s->value;
    }
    return std::nullopt;
}

std::optional<SelectionControlState> ControlState::selectionValue() const {
    if (const auto* s = std::get_if<SelectionControlState>(&value)) {
        return *s;
    }
    return std::nullopt;
}

InputEvent InputEvent::activate(TabId tabId, NodeId nodeId, QString eventName) {
    InputEvent ev;
    ev.tabId = tabId;
    ev.nodeId = nodeId;
    ev.kind = Kind::Activate;
    ev.eventName = std::move(eventName);
    return ev;
}

InputEvent InputEvent::editControl(TabId tabId, NodeId nodeId, ControlState state) {
    InputEvent ev;
    ev.tabId = tabId;
    ev.nodeId = nodeId;
    ev.kind = Kind::EditControl;
    ev.controlState = std::move(state);
    return ev;
}

InputEvent InputEvent::customEvent(
    TabId tabId,
    NodeId nodeId,
    QString eventName,
    QVariantMap payload) {
    InputEvent ev;
    ev.tabId = tabId;
    ev.nodeId = nodeId;
    ev.kind = Kind::CustomEvent;
    ev.eventName = std::move(eventName);
    ev.payload = std::move(payload);
    return ev;
}

InputEvent InputEvent::focusChanged(TabId tabId, NodeId nodeId, bool focused) {
    InputEvent ev;
    ev.tabId = tabId;
    ev.nodeId = nodeId;
    ev.kind = Kind::FocusChanged;
    ev.focused = focused;
    return ev;
}

QString toWireString(DialogKind kind) {
    switch (kind) {
    case DialogKind::Alert:
        return QStringLiteral("alert");
    case DialogKind::Confirm:
        return QStringLiteral("confirm");
    case DialogKind::Prompt:
        return QStringLiteral("prompt");
    }
    return QStringLiteral("alert");
}

QString toWireString(NavigationEventKind kind) {
    switch (kind) {
    case NavigationEventKind::Started:
        return QStringLiteral("started");
    case NavigationEventKind::Committed:
        return QStringLiteral("committed");
    case NavigationEventKind::Failed:
        return QStringLiteral("failed");
    }
    return QStringLiteral("started");
}

QString toWireString(ConnectionState state) {
    switch (state) {
    case ConnectionState::Connecting:
        return QStringLiteral("connecting");
    case ConnectionState::Connected:
        return QStringLiteral("connected");
    case ConnectionState::Disconnected:
        return QStringLiteral("disconnected");
    case ConnectionState::Error:
        return QStringLiteral("error");
    }
    return QStringLiteral("disconnected");
}

QString toWireString(LifecycleTemplateKind kind) {
    switch (kind) {
    case LifecycleTemplateKind::Connecting:
        return QStringLiteral("connecting");
    case LifecycleTemplateKind::Disconnected:
        return QStringLiteral("disconnected");
    case LifecycleTemplateKind::Error:
        return QStringLiteral("error");
    case LifecycleTemplateKind::NotFound:
        return QStringLiteral("not-found");
    }
    return QStringLiteral("error");
}

std::optional<LifecycleTemplateKind> lifecycleTemplateKindFromString(QStringView value) {
    const QString lowered = value.trimmed().toString().toLower();
    if (lowered == QLatin1StringView("connecting")) {
        return LifecycleTemplateKind::Connecting;
    }
    if (lowered == QLatin1StringView("disconnected")) {
        return LifecycleTemplateKind::Disconnected;
    }
    if (lowered == QLatin1StringView("error")) {
        return LifecycleTemplateKind::Error;
    }
    if (lowered == QLatin1StringView("not-found") || lowered == QLatin1StringView("not_found")) {
        return LifecycleTemplateKind::NotFound;
    }
    return std::nullopt;
}

QString toWireString(LifecyclePresentation presentation) {
    switch (presentation) {
    case LifecyclePresentation::Automatic:
        return QStringLiteral("automatic");
    case LifecyclePresentation::Overlay:
        return QStringLiteral("overlay");
    case LifecyclePresentation::Replace:
        return QStringLiteral("replace");
    }
    return QStringLiteral("automatic");
}

std::optional<LifecyclePresentation> lifecyclePresentationFromString(QStringView value) {
    const QString lowered = value.trimmed().toString().toLower();
    if (lowered == QLatin1StringView("automatic")) {
        return LifecyclePresentation::Automatic;
    }
    if (lowered == QLatin1StringView("overlay")) {
        return LifecyclePresentation::Overlay;
    }
    if (lowered == QLatin1StringView("replace")) {
        return LifecyclePresentation::Replace;
    }
    return std::nullopt;
}

QString toWireString(LifecycleTemplateTier tier) {
    switch (tier) {
    case LifecycleTemplateTier::LiveHead:
        return QStringLiteral("live-head");
    case LifecycleTemplateTier::PersistedHead:
        return QStringLiteral("persisted-head");
    case LifecycleTemplateTier::AppBundled:
        return QStringLiteral("app-bundled");
    case LifecycleTemplateTier::BuiltIn:
        return QStringLiteral("built-in");
    }
    return QStringLiteral("built-in");
}

LifecyclePresentation LifecycleTemplate::effectivePresentation() const {
    if (presentation != LifecyclePresentation::Automatic) {
        return presentation;
    }
    switch (kind) {
    case LifecycleTemplateKind::Connecting:
    case LifecycleTemplateKind::Disconnected:
        return LifecyclePresentation::Overlay;
    case LifecycleTemplateKind::Error:
    case LifecycleTemplateKind::NotFound:
        return LifecyclePresentation::Replace;
    }
    return LifecyclePresentation::Replace;
}

LifecycleTemplateStore::LifecycleTemplateStore()
    : m_builtIn{
          builtInTemplate(LifecycleTemplateKind::Connecting),
          builtInTemplate(LifecycleTemplateKind::Disconnected),
          builtInTemplate(LifecycleTemplateKind::Error),
          builtInTemplate(LifecycleTemplateKind::NotFound),
      } {}

void LifecycleTemplateStore::setLiveTemplate(LifecycleTemplate tmpl) {
    tmpl.sourceTier = LifecycleTemplateTier::LiveHead;
    m_live[kindIndex(tmpl.kind)] = std::move(tmpl);
}

void LifecycleTemplateStore::setLiveTemplates(const QVector<LifecycleTemplate>& templates) {
    clearLiveTemplates();
    for (const auto& tmpl : templates) {
        setLiveTemplate(tmpl);
    }
}

void LifecycleTemplateStore::clearLiveTemplates() {
    for (auto& slot : m_live) {
        slot.reset();
    }
}

void LifecycleTemplateStore::setPersistedTemplate(LifecycleTemplate tmpl) {
    tmpl.sourceTier = LifecycleTemplateTier::PersistedHead;
    m_persisted[kindIndex(tmpl.kind)] = std::move(tmpl);
}

void LifecycleTemplateStore::persistLiveTemplates() {
    for (std::size_t i = 0; i < kKindCount; ++i) {
        if (m_live[i].has_value()) {
            LifecycleTemplate copy = *m_live[i];
            copy.sourceTier = LifecycleTemplateTier::PersistedHead;
            m_persisted[i] = std::move(copy);
        }
    }
}

void LifecycleTemplateStore::clearPersistedTemplates() {
    for (auto& slot : m_persisted) {
        slot.reset();
    }
}

void LifecycleTemplateStore::setAppBundledTemplate(LifecycleTemplate tmpl) {
    tmpl.sourceTier = LifecycleTemplateTier::AppBundled;
    m_appBundled[kindIndex(tmpl.kind)] = std::move(tmpl);
}

void LifecycleTemplateStore::clearAppBundledTemplates() {
    for (auto& slot : m_appBundled) {
        slot.reset();
    }
}

void LifecycleTemplateStore::updateFromHead(
    const QVector<LifecycleTemplate>& liveTemplates,
    bool alsoPersist) {
    setLiveTemplates(liveTemplates);
    if (alsoPersist) {
        persistLiveTemplates();
    }
}

LifecycleTemplate LifecycleTemplateStore::resolve(LifecycleTemplateKind kind) const {
    const std::size_t idx = kindIndex(kind);
    if (m_live[idx].has_value()) {
        return *m_live[idx];
    }
    if (m_persisted[idx].has_value()) {
        return *m_persisted[idx];
    }
    if (m_appBundled[idx].has_value()) {
        return *m_appBundled[idx];
    }
    return m_builtIn[idx];
}

std::optional<LifecycleTemplate> LifecycleTemplateStore::resolveFromTier(
    LifecycleTemplateKind kind,
    LifecycleTemplateTier tier) const {
    const std::size_t idx = kindIndex(kind);
    switch (tier) {
    case LifecycleTemplateTier::LiveHead:
        return m_live[idx];
    case LifecycleTemplateTier::PersistedHead:
        return m_persisted[idx];
    case LifecycleTemplateTier::AppBundled:
        return m_appBundled[idx];
    case LifecycleTemplateTier::BuiltIn:
        return m_builtIn[idx];
    }
    return std::nullopt;
}

LifecycleTemplate LifecycleTemplateStore::builtInTemplate(LifecycleTemplateKind kind) {
    LifecycleTemplate tmpl;
    tmpl.kind = kind;
    tmpl.presentation = LifecyclePresentation::Automatic;
    tmpl.sourceTier = LifecycleTemplateTier::BuiltIn;

    switch (kind) {
    case LifecycleTemplateKind::Connecting:
        tmpl.vmlMarkup = QStringLiteral(
            "<ColumnLayout class=\"fyre-lifecycle fyre-connecting\" spacing=\"12\">"
            "<BusyIndicator running=\"true\"/>"
            "<Label text=\"Connecting...\"/>"
            "</ColumnLayout>");
        break;
    case LifecycleTemplateKind::Disconnected:
        tmpl.vmlMarkup = QStringLiteral(
            "<ColumnLayout class=\"fyre-lifecycle fyre-disconnected\" spacing=\"12\">"
            "<Label text=\"Offline\"/>"
            "<Label text=\"Connection lost. Waiting to reconnect.\"/>"
            "</ColumnLayout>");
        break;
    case LifecycleTemplateKind::Error:
        tmpl.vmlMarkup = QStringLiteral(
            "<ColumnLayout class=\"fyre-lifecycle fyre-error\" spacing=\"12\">"
            "<Label text=\"Something went wrong\"/>"
            "<Button text=\"Retry\" action=\"reload\"/>"
            "</ColumnLayout>");
        break;
    case LifecycleTemplateKind::NotFound:
        tmpl.vmlMarkup = QStringLiteral(
            "<ColumnLayout class=\"fyre-lifecycle fyre-not-found\" spacing=\"12\">"
            "<Label text=\"404 — Not Found\"/>"
            "<Button text=\"Go Back\" action=\"back\"/>"
            "</ColumnLayout>");
        break;
    }

    return tmpl;
}

} // namespace fyre::bridge
