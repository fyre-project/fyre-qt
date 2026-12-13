#pragma once

#include <QMap>
#include <QMetaType>
#include <QString>
#include <QStringList>
#include <QStringView>
#include <QVariantMap>
#include <QVector>
#include <QtGlobal>

#include <array>
#include <optional>
#include <utility>
#include <variant>

namespace fyre::bridge {

using NodeId = quint64;
using TabId = quint64;

inline constexpr NodeId kInvalidNodeId = 0;
inline constexpr TabId kInvalidTabId = 0;

inline constexpr QLatin1StringView kDialectName{"qt"};
inline constexpr QLatin1StringView kVmlMediaType{"text/qt+vml"};
inline constexpr QLatin1StringView kLegacyVmlMediaType{"application/qt+vml"};
inline constexpr QLatin1StringView kVssMediaType{"text/qt+vss"};
inline constexpr QLatin1StringView kLegacyVssMediaType{"application/qt+vss"};
inline constexpr QLatin1StringView kGenericVssMediaType{"text/vss"};

enum class NodeKind {
    Element,
    Text,
    Fragment,
};

[[nodiscard]] QString toWireString(NodeKind kind);

struct SubtreeNode {
    NodeId id = kInvalidNodeId;
    NodeKind kind = NodeKind::Element;
    QString tag;
    QString text;
    QMap<QString, QString> attributes;
    QVector<SubtreeNode> children;

    [[nodiscard]] std::optional<QString> attribute(QStringView name) const;
    [[nodiscard]] QStringList classList() const;
    [[nodiscard]] bool hasClass(QStringView className) const;
    [[nodiscard]] const SubtreeNode* findById(NodeId targetId) const;
    [[nodiscard]] SubtreeNode* findById(NodeId targetId);

    [[nodiscard]] bool operator==(const SubtreeNode& other) const = default;
};

struct ReplaceRootOp {
    SubtreeNode root;
    [[nodiscard]] bool operator==(const ReplaceRootOp& other) const = default;
};

struct CreateNodeOp {
    SubtreeNode node;
    [[nodiscard]] bool operator==(const CreateNodeOp& other) const = default;
};

struct InsertChildOp {
    NodeId parentId = kInvalidNodeId;
    NodeId childId = kInvalidNodeId;
    int index = -1;
    std::optional<SubtreeNode> node;
    [[nodiscard]] bool operator==(const InsertChildOp& other) const = default;
};

struct RemoveNodeOp {
    NodeId nodeId = kInvalidNodeId;
    [[nodiscard]] bool operator==(const RemoveNodeOp& other) const = default;
};

struct SetAttributeOp {
    NodeId nodeId = kInvalidNodeId;
    QString name;
    QString value;
    [[nodiscard]] bool operator==(const SetAttributeOp& other) const = default;
};

struct RemoveAttributeOp {
    NodeId nodeId = kInvalidNodeId;
    QString name;
    [[nodiscard]] bool operator==(const RemoveAttributeOp& other) const = default;
};

struct SetTextOp {
    NodeId nodeId = kInvalidNodeId;
    QString text;
    [[nodiscard]] bool operator==(const SetTextOp& other) const = default;
};

struct SetInternedStylesOp {
    NodeId nodeId = kInvalidNodeId;
    QVector<quint32> styleIds;
    [[nodiscard]] bool operator==(const SetInternedStylesOp& other) const = default;
};

struct ClearStylesOp {
    NodeId nodeId = kInvalidNodeId;
    [[nodiscard]] bool operator==(const ClearStylesOp& other) const = default;
};

using RenderOpPayload = std::variant<
    ReplaceRootOp,
    CreateNodeOp,
    InsertChildOp,
    RemoveNodeOp,
    SetAttributeOp,
    RemoveAttributeOp,
    SetTextOp,
    SetInternedStylesOp,
    ClearStylesOp>;

struct RenderOp {
    enum class Kind {
        ReplaceRoot,
        CreateNode,
        InsertChild,
        RemoveNode,
        SetAttribute,
        RemoveAttribute,
        SetText,
        SetInternedStyles,
        ClearStyles,
    };

    RenderOpPayload payload;

    RenderOp() : payload(ClearStylesOp{}) {}
    explicit RenderOp(RenderOpPayload p) : payload(std::move(p)) {}

    [[nodiscard]] Kind kind() const;

    template <typename T>
    [[nodiscard]] bool is() const {
        return std::holds_alternative<T>(payload);
    }

    template <typename T>
    [[nodiscard]] const T& as() const {
        return std::get<T>(payload);
    }

    template <typename T>
    [[nodiscard]] T& as() {
        return std::get<T>(payload);
    }

    template <typename T>
    [[nodiscard]] const T* getIf() const {
        return std::get_if<T>(&payload);
    }

    template <typename Visitor>
    decltype(auto) visit(Visitor&& visitor) const {
        return std::visit(std::forward<Visitor>(visitor), payload);
    }

    [[nodiscard]] static RenderOp replaceRoot(SubtreeNode root);
    [[nodiscard]] static RenderOp createNode(SubtreeNode node);
    [[nodiscard]] static RenderOp insertChild(NodeId parentId, NodeId childId, int index = -1);
    [[nodiscard]] static RenderOp insertChild(NodeId parentId, SubtreeNode node, int index = -1);
    [[nodiscard]] static RenderOp removeNode(NodeId nodeId);
    [[nodiscard]] static RenderOp setAttribute(NodeId nodeId, QString name, QString value);
    [[nodiscard]] static RenderOp removeAttribute(NodeId nodeId, QString name);
    [[nodiscard]] static RenderOp setText(NodeId nodeId, QString text);
    [[nodiscard]] static RenderOp setInternedStyles(NodeId nodeId, QVector<quint32> styleIds);
    [[nodiscard]] static RenderOp clearStyles(NodeId nodeId);

    [[nodiscard]] bool operator==(const RenderOp& other) const = default;
};

enum class DiagnosticSeverity {
    Info,
    Warning,
    Error,
};

[[nodiscard]] QString toWireString(DiagnosticSeverity severity);

struct Diagnostic {
    DiagnosticSeverity severity = DiagnosticSeverity::Info;
    QString code;
    QString message;
    std::optional<NodeId> nodeId;

    [[nodiscard]] bool operator==(const Diagnostic& other) const = default;
};

struct FontFaceDescriptor {
    QString family;
    QString src;
    QString weight;
    QString style;
    QString display;

    [[nodiscard]] bool operator==(const FontFaceDescriptor& other) const = default;
};

struct RenderCommit {
    TabId tabId = kInvalidTabId;
    quint64 revision = 0;
    QVector<RenderOp> ops;
    QStringList styleTable;
    QVector<Diagnostic> diagnostics;
    QVector<FontFaceDescriptor> fontFaces;
    QString title;
    QMap<QString, QString> meta;

    [[nodiscard]] bool operator==(const RenderCommit& other) const = default;
};

struct TextControlState {
    QString text;
    [[nodiscard]] bool operator==(const TextControlState& other) const = default;
};

struct BoolControlState {
    bool value = false;
    [[nodiscard]] bool operator==(const BoolControlState& other) const = default;
};

struct NumberControlState {
    double value = 0.0;
    [[nodiscard]] bool operator==(const NumberControlState& other) const = default;
};

struct SelectionControlState {
    QStringList selectedValues;
    int selectedIndex = -1;
    [[nodiscard]] bool operator==(const SelectionControlState& other) const = default;
};

struct ControlState {
    enum class Kind {
        Text,
        Bool,
        Number,
        Selection,
    };

    using Value = std::variant<
        TextControlState,
        BoolControlState,
        NumberControlState,
        SelectionControlState>;

    Value value;

    ControlState() : value(TextControlState{}) {}
    explicit ControlState(Value v) : value(std::move(v)) {}

    [[nodiscard]] Kind kind() const;
    [[nodiscard]] static ControlState fromText(QString text);
    [[nodiscard]] static ControlState fromBool(bool val);
    [[nodiscard]] static ControlState fromNumber(double val);
    [[nodiscard]] static ControlState fromSelection(QStringList values, int selectedIndex = -1);

    [[nodiscard]] std::optional<QString> textValue() const;
    [[nodiscard]] std::optional<bool> boolValue() const;
    [[nodiscard]] std::optional<double> numberValue() const;
    [[nodiscard]] std::optional<SelectionControlState> selectionValue() const;

    [[nodiscard]] bool operator==(const ControlState& other) const = default;
};

struct InputEvent {
    enum class Kind {
        Activate,
        EditControl,
        CustomEvent,
        FocusChanged,
    };

    TabId tabId = kInvalidTabId;
    NodeId nodeId = kInvalidNodeId;
    Kind kind = Kind::Activate;
    QString eventName;
    std::optional<ControlState> controlState;
    QVariantMap payload;
    bool focused = false;

    [[nodiscard]] static InputEvent activate(TabId tabId, NodeId nodeId, QString eventName = {});
    [[nodiscard]] static InputEvent editControl(TabId tabId, NodeId nodeId, ControlState state);
    [[nodiscard]] static InputEvent customEvent(TabId tabId, NodeId nodeId, QString eventName, QVariantMap payload = {});
    [[nodiscard]] static InputEvent focusChanged(TabId tabId, NodeId nodeId, bool focused);

    [[nodiscard]] bool operator==(const InputEvent& other) const = default;
};

enum class DialogKind {
    Alert,
    Confirm,
    Prompt,
};

[[nodiscard]] QString toWireString(DialogKind kind);

struct DialogRequest {
    quint64 requestId = 0;
    TabId tabId = kInvalidTabId;
    DialogKind kind = DialogKind::Alert;
    QString title;
    QString message;
    QString defaultText;
    QString confirmLabel;
    QString cancelLabel;

    [[nodiscard]] bool operator==(const DialogRequest& other) const = default;
};

struct DialogResponse {
    quint64 requestId = 0;
    TabId tabId = kInvalidTabId;
    bool accepted = false;
    std::optional<QString> inputText;

    [[nodiscard]] bool operator==(const DialogResponse& other) const = default;
};

enum class NavigationEventKind {
    Started,
    Committed,
    Failed,
};

[[nodiscard]] QString toWireString(NavigationEventKind kind);

struct NavigationEvent {
    TabId tabId = kInvalidTabId;
    NavigationEventKind kind = NavigationEventKind::Started;
    QString path;
    int statusCode = 200;
    bool fromCache = false;
    QString errorMessage;

    [[nodiscard]] bool operator==(const NavigationEvent& other) const = default;
};

enum class ConnectionState {
    Connecting,
    Connected,
    Disconnected,
    Error,
};

[[nodiscard]] QString toWireString(ConnectionState state);

enum class LifecycleTemplateKind {
    Connecting = 0,
    Disconnected = 1,
    Error = 2,
    NotFound = 3,
};

[[nodiscard]] QString toWireString(LifecycleTemplateKind kind);
[[nodiscard]] std::optional<LifecycleTemplateKind> lifecycleTemplateKindFromString(QStringView value);

enum class LifecyclePresentation {
    Automatic,
    Overlay,
    Replace,
};

[[nodiscard]] QString toWireString(LifecyclePresentation presentation);
[[nodiscard]] std::optional<LifecyclePresentation> lifecyclePresentationFromString(QStringView value);

enum class LifecycleTemplateTier {
    LiveHead = 0,
    PersistedHead = 1,
    AppBundled = 2,
    BuiltIn = 3,
};

[[nodiscard]] QString toWireString(LifecycleTemplateTier tier);

struct LifecycleTemplate {
    LifecycleTemplateKind kind = LifecycleTemplateKind::Connecting;
    LifecyclePresentation presentation = LifecyclePresentation::Automatic;
    LifecycleTemplateTier sourceTier = LifecycleTemplateTier::BuiltIn;
    QString vmlMarkup;
    std::optional<SubtreeNode> parsedRoot;

    [[nodiscard]] LifecyclePresentation effectivePresentation() const;

    [[nodiscard]] bool operator==(const LifecycleTemplate& other) const = default;
};

class LifecycleTemplateStore {
public:
    LifecycleTemplateStore();

    void setLiveTemplate(LifecycleTemplate tmpl);
    void setLiveTemplates(const QVector<LifecycleTemplate>& templates);
    void clearLiveTemplates();

    void setPersistedTemplate(LifecycleTemplate tmpl);
    void persistLiveTemplates();
    void clearPersistedTemplates();

    void setAppBundledTemplate(LifecycleTemplate tmpl);
    void clearAppBundledTemplates();

    void updateFromHead(const QVector<LifecycleTemplate>& liveTemplates, bool alsoPersist = true);

    [[nodiscard]] LifecycleTemplate resolve(LifecycleTemplateKind kind) const;
    [[nodiscard]] std::optional<LifecycleTemplate> resolveFromTier(
        LifecycleTemplateKind kind,
        LifecycleTemplateTier tier) const;

    [[nodiscard]] static LifecycleTemplate builtInTemplate(LifecycleTemplateKind kind);

private:
    static constexpr std::size_t kKindCount = 4;
    static constexpr std::size_t kindIndex(LifecycleTemplateKind kind) {
        return static_cast<std::size_t>(kind);
    }

    std::array<std::optional<LifecycleTemplate>, kKindCount> m_live;
    std::array<std::optional<LifecycleTemplate>, kKindCount> m_persisted;
    std::array<std::optional<LifecycleTemplate>, kKindCount> m_appBundled;
    std::array<LifecycleTemplate, kKindCount> m_builtIn;
};

} // namespace fyre::bridge

Q_DECLARE_METATYPE(fyre::bridge::RenderCommit)
Q_DECLARE_METATYPE(fyre::bridge::NavigationEvent)
Q_DECLARE_METATYPE(fyre::bridge::DialogRequest)
Q_DECLARE_METATYPE(fyre::bridge::DialogResponse)
Q_DECLARE_METATYPE(fyre::bridge::ConnectionState)
