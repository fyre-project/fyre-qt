#include "fyre/bridge/types.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>

#include <algorithm>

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

QString toWireString(ScrollAnchor anchor) {
    switch (anchor) {
    case ScrollAnchor::Top:
        return QStringLiteral("top");
    case ScrollAnchor::Center:
        return QStringLiteral("center");
    case ScrollAnchor::Bottom:
        return QStringLiteral("bottom");
    case ScrollAnchor::Leading:
        return QStringLiteral("leading");
    case ScrollAnchor::Trailing:
        return QStringLiteral("trailing");
    case ScrollAnchor::Nearest:
        return QStringLiteral("nearest");
    }
    return QStringLiteral("nearest");
}

QString toWireString(ControlStateSchema schema) {
    switch (schema) {
    case ControlStateSchema::None:
        return QStringLiteral("none");
    case ControlStateSchema::Text:
        return QStringLiteral("text");
    case ControlStateSchema::Checked:
        return QStringLiteral("checked");
    case ControlStateSchema::Selection:
        return QStringLiteral("selection");
    case ControlStateSchema::Numeric:
        return QStringLiteral("numeric");
    case ControlStateSchema::Date:
        return QStringLiteral("date");
    case ControlStateSchema::MultiDate:
        return QStringLiteral("multi_date");
    case ControlStateSchema::Color:
        return QStringLiteral("color");
    }
    return QStringLiteral("none");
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
    QVector<const SubtreeNode*> stack;
    stack.append(this);
    while (!stack.isEmpty()) {
        const SubtreeNode* cur = stack.back();
        stack.pop_back();
        if (cur->id == targetId) {
            return cur;
        }
        for (qsizetype i = cur->children.size(); i > 0; --i) {
            stack.append(&cur->children[i - 1]);
        }
    }
    return nullptr;
}

SubtreeNode* SubtreeNode::findById(NodeId targetId) {
    QVector<SubtreeNode*> stack;
    stack.append(this);
    while (!stack.isEmpty()) {
        SubtreeNode* cur = stack.back();
        stack.pop_back();
        if (cur->id == targetId) {
            return cur;
        }
        for (qsizetype i = cur->children.size(); i > 0; --i) {
            stack.append(&cur->children[i - 1]);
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

RenderOp RenderOp::setControlState(NodeId nodeId, ControlState state) {
    return RenderOp{SetControlStateOp{nodeId, std::move(state)}};
}

RenderOp RenderOp::setFocus(std::optional<NodeId> nodeId) {
    return RenderOp{SetFocusOp{nodeId}};
}

RenderOp RenderOp::setInteractionStates(NodeId nodeId, quint32 states) {
    return RenderOp{SetInteractionStatesOp{nodeId, states}};
}

RenderOp RenderOp::scrollTo(NodeId nodeId, double x, double y, bool animated) {
    return RenderOp{ScrollToOp{nodeId, x, y, animated}};
}

RenderOp RenderOp::scrollIntoView(NodeId nodeId, ScrollAnchor anchor, bool animated) {
    return RenderOp{ScrollIntoViewOp{nodeId, anchor, animated}};
}

RenderOp RenderOp::setResolvedStyles(NodeId nodeId, std::optional<QStringList> statements) {
    return RenderOp{SetResolvedStylesOp{nodeId, std::move(statements)}};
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

ControlStateSchema ControlState::schema() const {
    switch (kind()) {
    case Kind::None:
        return ControlStateSchema::None;
    case Kind::Text:
        return ControlStateSchema::Text;
    case Kind::Bool:
        return ControlStateSchema::Checked;
    case Kind::Selection:
        return ControlStateSchema::Selection;
    case Kind::Number:
        return ControlStateSchema::Numeric;
    case Kind::Date:
        return ControlStateSchema::Date;
    case Kind::MultiDate:
        return ControlStateSchema::MultiDate;
    case Kind::Color:
        return ControlStateSchema::Color;
    }
    return ControlStateSchema::None;
}

ControlState ControlState::fromNone() {
    return ControlState{NoneControlState{}};
}

ControlState ControlState::fromText(
    QString text,
    std::optional<qint32> selectionStart,
    std::optional<qint32> selectionEnd) {
    return ControlState{TextControlState{std::move(text), selectionStart, selectionEnd}};
}

ControlState ControlState::fromBool(bool val) {
    return ControlState{BoolControlState{val}};
}

ControlState ControlState::fromNumber(
    double val,
    std::optional<double> min,
    std::optional<double> max,
    std::optional<double> step) {
    return ControlState{NumberControlState{val, min, max, step}};
}

ControlState ControlState::fromSelection(QStringList values, int selectedIndex) {
    return ControlState{SelectionControlState{std::move(values), selectedIndex}};
}

ControlState ControlState::fromDate(QString isoDate) {
    return ControlState{DateControlState{std::move(isoDate)}};
}

ControlState ControlState::fromMultiDate(QStringList isoDates) {
    return ControlState{MultiDateControlState{std::move(isoDates)}};
}

ControlState ControlState::fromColor(QString colorHex) {
    return ControlState{ColorControlState{std::move(colorHex)}};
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

std::optional<QString> ControlState::dateValue() const {
    if (const auto* s = std::get_if<DateControlState>(&value)) {
        return s->isoDate;
    }
    return std::nullopt;
}

std::optional<QStringList> ControlState::multiDateValue() const {
    if (const auto* s = std::get_if<MultiDateControlState>(&value)) {
        return s->isoDates;
    }
    return std::nullopt;
}

std::optional<QString> ControlState::colorValue() const {
    if (const auto* s = std::get_if<ColorControlState>(&value)) {
        return s->colorHex;
    }
    return std::nullopt;
}

QVariantMap ControlState::toVariantMap() const {
    QVariantMap out;
    out.insert(QStringLiteral("schema"), toWireString(schema()));
    if (const auto* s = std::get_if<TextControlState>(&value)) {
        out.insert(QStringLiteral("text"), s->text);
        if (s->selectionStart.has_value()) {
            out.insert(QStringLiteral("selectionStart"), *s->selectionStart);
        }
        if (s->selectionEnd.has_value()) {
            out.insert(QStringLiteral("selectionEnd"), *s->selectionEnd);
        }
    } else if (const auto* b = std::get_if<BoolControlState>(&value)) {
        out.insert(QStringLiteral("checked"), b->value);
    } else if (const auto* n = std::get_if<NumberControlState>(&value)) {
        out.insert(QStringLiteral("value"), n->value);
        if (n->min.has_value()) {
            out.insert(QStringLiteral("min"), *n->min);
        }
        if (n->max.has_value()) {
            out.insert(QStringLiteral("max"), *n->max);
        }
        if (n->step.has_value()) {
            out.insert(QStringLiteral("step"), *n->step);
        }
    } else if (const auto* sel = std::get_if<SelectionControlState>(&value)) {
        out.insert(QStringLiteral("selectedValues"), sel->selectedValues);
        out.insert(QStringLiteral("selectedIndex"), sel->selectedIndex);
    } else if (const auto* d = std::get_if<DateControlState>(&value)) {
        out.insert(QStringLiteral("date"), d->isoDate);
    } else if (const auto* md = std::get_if<MultiDateControlState>(&value)) {
        out.insert(QStringLiteral("dates"), md->isoDates);
    } else if (const auto* c = std::get_if<ColorControlState>(&value)) {
        out.insert(QStringLiteral("color"), c->colorHex);
    }
    return out;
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
    QVariantMap payload,
    std::optional<QString> detailJson) {
    InputEvent ev;
    ev.tabId = tabId;
    ev.nodeId = nodeId;
    ev.kind = Kind::CustomEvent;
    ev.eventName = std::move(eventName);
    ev.payload = std::move(payload);
    ev.detailJson = std::move(detailJson);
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

InputEvent InputEvent::keyEvent(
    TabId tabId,
    std::optional<NodeId> nodeId,
    QString key,
    QString code,
    bool isDown,
    quint32 modifiers) {
    InputEvent ev;
    ev.tabId = tabId;
    ev.nodeId = nodeId.value_or(kInvalidNodeId);
    ev.kind = Kind::Key;
    ev.key = std::move(key);
    ev.code = std::move(code);
    ev.isDown = isDown;
    ev.modifiers = modifiers;
    return ev;
}

InputEvent InputEvent::imeEvent(TabId tabId, NodeId nodeId, ImePhase phase, QString text) {
    InputEvent ev;
    ev.tabId = tabId;
    ev.nodeId = nodeId;
    ev.kind = Kind::Ime;
    ev.imePhase = phase;
    ev.imeText = std::move(text);
    return ev;
}

InputEvent InputEvent::hoverEvent(TabId tabId, NodeId nodeId, bool hovering) {
    InputEvent ev;
    ev.tabId = tabId;
    ev.nodeId = nodeId;
    ev.kind = Kind::Hover;
    ev.hovering = hovering;
    return ev;
}

InputEvent InputEvent::attributeMutation(
    TabId tabId,
    NodeId nodeId,
    QString attributeName,
    std::optional<QString> attributeValue,
    QString eventName,
    std::optional<QString> detailJson) {
    InputEvent ev;
    ev.tabId = tabId;
    ev.nodeId = nodeId;
    ev.kind = Kind::AttributeMutation;
    ev.attributeName = std::move(attributeName);
    ev.attributeValue = std::move(attributeValue);
    ev.eventName = std::move(eventName);
    ev.detailJson = std::move(detailJson);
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

QString toWireString(PresentationHint hint) {
    switch (hint) {
    case PresentationHint::None:
        return QStringLiteral("none");
    case PresentationHint::Push:
        return QStringLiteral("push");
    case PresentationHint::Replace:
        return QStringLiteral("replace");
    case PresentationHint::Sheet:
        return QStringLiteral("sheet");
    case PresentationHint::FullScreenCover:
        return QStringLiteral("fullScreenCover");
    case PresentationHint::PopToRoot:
        return QStringLiteral("popToRoot");
    }
    return QStringLiteral("none");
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
    case ConnectionState::Launch:
        return QStringLiteral("launch");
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
    case LifecycleTemplateKind::Launch:
        return QStringLiteral("launch");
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
    if (lowered == QLatin1StringView("launch")) {
        return LifecycleTemplateKind::Launch;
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
    case LifecycleTemplateKind::Launch:
        return LifecyclePresentation::Replace;
    }
    return LifecyclePresentation::Replace;
}

QString LifecycleTemplateStore::defaultCacheDirectory() {
    const QString base = QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
    if (base.isEmpty()) {
        return QDir::tempPath() + QStringLiteral("/fyre-lifecycle");
    }
    return base + QStringLiteral("/fyre-lifecycle");
}

LifecycleTemplateStore::LifecycleTemplateStore()
    : m_builtIn{
          builtInTemplate(LifecycleTemplateKind::Connecting),
          builtInTemplate(LifecycleTemplateKind::Disconnected),
          builtInTemplate(LifecycleTemplateKind::Error),
          builtInTemplate(LifecycleTemplateKind::NotFound),
          builtInTemplate(LifecycleTemplateKind::Launch),
      } {}

QString LifecycleTemplateStore::originCacheFilePath(const QString& origin) const {
    const QString dir = m_cacheDirectory.isEmpty() ? defaultCacheDirectory() : m_cacheDirectory;
    const QString normalizedOrigin = origin.trimmed().isEmpty() ? QStringLiteral("default") : origin.trimmed().toLower();
    const QByteArray hash = QCryptographicHash::hash(normalizedOrigin.toUtf8(), QCryptographicHash::Sha256).toHex();
    return QDir(dir).filePath(QString::fromLatin1(hash.left(24)) + QStringLiteral(".json"));
}

void LifecycleTemplateStore::enableDiskPersistence(const QString& origin, const QString& cacheDirectory) {
    m_diskPersistenceEnabled = true;
    m_origin = origin.trimmed().isEmpty() ? QStringLiteral("default") : origin.trimmed();
    m_cacheDirectory = cacheDirectory.trimmed().isEmpty() ? defaultCacheDirectory() : cacheDirectory.trimmed();
    QDir().mkpath(m_cacheDirectory);
    loadFromDisk();
}

void LifecycleTemplateStore::disableDiskPersistence() {
    m_diskPersistenceEnabled = false;
}

bool LifecycleTemplateStore::setOrigin(const QString& origin) {
    const QString next = origin.trimmed().isEmpty() ? QStringLiteral("default") : origin.trimmed();
    if (next == m_origin && m_diskPersistenceEnabled) {
        return true;
    }
    m_origin = next;
    for (auto& slot : m_persisted) {
        slot.reset();
    }
    if (m_diskPersistenceEnabled) {
        return loadFromDisk();
    }
    return true;
}

void LifecycleTemplateStore::evictOldOriginsIfNeeded() const {
    if (!m_diskPersistenceEnabled || m_cacheDirectory.isEmpty()) {
        return;
    }
    QDir dir(m_cacheDirectory);
    if (!dir.exists()) {
        return;
    }
    QFileInfoList files = dir.entryInfoList({QStringLiteral("*.json")}, QDir::Files);
    if (files.size() <= kMaxCachedOrigins) {
        return;
    }

    struct OriginEntry {
        QString filePath;
        qint64 updatedAtMs = 0;
    };
    QVector<OriginEntry> entries;
    entries.reserve(files.size());
    for (const QFileInfo& fi : files) {
        qint64 ts = fi.lastModified().toMSecsSinceEpoch();
        QFile f(fi.absoluteFilePath());
        if (f.open(QIODevice::ReadOnly)) {
            const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
            if (doc.isObject()) {
                const QJsonValue v = doc.object().value(QStringLiteral("updatedAtMs"));
                if (v.isDouble()) {
                    ts = static_cast<qint64>(v.toDouble());
                }
            }
        }
        entries.append(OriginEntry{fi.absoluteFilePath(), ts});
    }

    std::sort(entries.begin(), entries.end(), [](const OriginEntry& a, const OriginEntry& b) {
        return a.updatedAtMs < b.updatedAtMs;
    });

    const int toRemove = static_cast<int>(entries.size()) - kMaxCachedOrigins;
    for (int i = 0; i < toRemove; ++i) {
        QFile::remove(entries[i].filePath);
    }
}

bool LifecycleTemplateStore::flushToDisk() {
    if (!m_diskPersistenceEnabled) {
        return false;
    }
    const QString dirPath = m_cacheDirectory.isEmpty() ? defaultCacheDirectory() : m_cacheDirectory;
    QDir().mkpath(dirPath);
    const QString path = originCacheFilePath(m_origin);

    QJsonArray arr;
    for (std::size_t i = 0; i < kKindCount; ++i) {
        if (!m_persisted[i].has_value()) {
            continue;
        }
        const LifecycleTemplate& t = *m_persisted[i];
        QJsonObject obj;
        obj.insert(QStringLiteral("kind"), toWireString(t.kind));
        obj.insert(QStringLiteral("presentation"), toWireString(t.presentation));
        obj.insert(QStringLiteral("vmlMarkup"), t.vmlMarkup);
        arr.append(obj);
    }

    if (arr.isEmpty()) {
        QFile::remove(path);
        return true;
    }

    QJsonObject root;
    root.insert(QStringLiteral("schemaVersion"), kSchemaVersion);
    root.insert(QStringLiteral("origin"), m_origin);
    root.insert(QStringLiteral("updatedAtMs"), static_cast<double>(QDateTime::currentMSecsSinceEpoch()));
    root.insert(QStringLiteral("templates"), arr);

    const QByteArray json = QJsonDocument(root).toJson(QJsonDocument::Compact);
    if (json.size() > kMaxOriginCacheBytes) {
        return false;
    }

    QSaveFile saveFile(path);
    if (!saveFile.open(QIODevice::WriteOnly)) {
        return false;
    }
    if (saveFile.write(json) != json.size()) {
        saveFile.cancelWriting();
        return false;
    }
    const bool committed = saveFile.commit();
    if (committed) {
        evictOldOriginsIfNeeded();
    }
    return committed;
}

bool LifecycleTemplateStore::loadFromDisk() {
    if (!m_diskPersistenceEnabled) {
        return false;
    }
    const QString path = originCacheFilePath(m_origin);
    QFile file(path);
    if (!file.exists() || !file.open(QIODevice::ReadOnly)) {
        return false;
    }
    const QByteArray raw = file.read(kMaxOriginCacheBytes + 1);
    if (raw.size() > kMaxOriginCacheBytes) {
        return false;
    }

    const QJsonDocument doc = QJsonDocument::fromJson(raw);
    if (!doc.isObject()) {
        return false;
    }
    const QJsonObject root = doc.object();
    if (root.value(QStringLiteral("schemaVersion")).toInt(-1) != kSchemaVersion) {
        return false;
    }

    for (auto& slot : m_persisted) {
        slot.reset();
    }

    const QJsonArray arr = root.value(QStringLiteral("templates")).toArray();
    for (const QJsonValue& val : arr) {
        if (!val.isObject()) {
            continue;
        }
        const QJsonObject obj = val.toObject();
        const auto kind = lifecycleTemplateKindFromString(obj.value(QStringLiteral("kind")).toString());
        if (!kind.has_value()) {
            continue;
        }
        LifecycleTemplate tmpl;
        tmpl.kind = *kind;
        tmpl.presentation = lifecyclePresentationFromString(obj.value(QStringLiteral("presentation")).toString())
                                .value_or(LifecyclePresentation::Automatic);
        tmpl.sourceTier = LifecycleTemplateTier::PersistedHead;
        tmpl.vmlMarkup = obj.value(QStringLiteral("vmlMarkup")).toString();
        m_persisted[kindIndex(*kind)] = std::move(tmpl);
    }
    return true;
}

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
    if (m_diskPersistenceEnabled) {
        (void)flushToDisk();
    }
}

void LifecycleTemplateStore::persistLiveTemplates() {
    bool changed = false;
    for (std::size_t i = 0; i < kKindCount; ++i) {
        if (m_live[i].has_value()) {
            LifecycleTemplate copy = *m_live[i];
            copy.sourceTier = LifecycleTemplateTier::PersistedHead;
            m_persisted[i] = std::move(copy);
            changed = true;
        }
    }
    if (changed && m_diskPersistenceEnabled) {
        (void)flushToDisk();
    }
}

void LifecycleTemplateStore::clearPersistedTemplates() {
    for (auto& slot : m_persisted) {
        slot.reset();
    }
    if (m_diskPersistenceEnabled) {
        (void)flushToDisk();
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
    case LifecycleTemplateKind::Launch:
        tmpl.vmlMarkup = QStringLiteral(
            "<ColumnLayout class=\"fyre-lifecycle fyre-launch\" spacing=\"12\">"
            "<BusyIndicator running=\"true\"/>"
            "<Label text=\"Starting Fyre...\"/>"
            "</ColumnLayout>");
        break;
    }

    return tmpl;
}

QVariantMap DevToolsInfo::toVariantMap() const {
    return QVariantMap{
        {QStringLiteral("active"), active},
        {QStringLiteral("inspectorUrl"), inspectorUrl},
        {QStringLiteral("frontendUrl"), frontendUrl},
        {QStringLiteral("mcpUrl"), mcpUrl},
        {QStringLiteral("port"), static_cast<int>(port)},
    };
}

} // namespace fyre::bridge
