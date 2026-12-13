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

namespace InteractionStateBits {
inline constexpr quint32 kHover = 1u << 0;
inline constexpr quint32 kActive = 1u << 1;
inline constexpr quint32 kFocus = 1u << 2;
inline constexpr quint32 kFocusVisible = 1u << 3;
inline constexpr quint32 kDisabled = 1u << 4;
inline constexpr quint32 kChecked = 1u << 5;
} // namespace InteractionStateBits

enum class NodeKind {
    Element,
    Text,
    Fragment,
};

[[nodiscard]] QString toWireString(NodeKind kind);

enum class ScrollAnchor : quint8 {
    Top = 0,
    Center = 1,
    Bottom = 2,
    Leading = 3,
    Trailing = 4,
    Nearest = 5,
};

[[nodiscard]] QString toWireString(ScrollAnchor anchor);

enum class ControlStateSchema : quint8 {
    None = 0,
    Text = 1,
    Checked = 2,
    Selection = 3,
    Numeric = 4,
    Date = 5,
    MultiDate = 6,
    Color = 7,
};

[[nodiscard]] QString toWireString(ControlStateSchema schema);

struct NoneControlState {
    [[nodiscard]] bool operator==(const NoneControlState& other) const = default;
};

struct TextControlState {
    QString text;
    std::optional<qint32> selectionStart;
    std::optional<qint32> selectionEnd;
    [[nodiscard]] bool operator==(const TextControlState& other) const = default;
};

struct BoolControlState {
    bool value = false;
    [[nodiscard]] bool operator==(const BoolControlState& other) const = default;
};

struct NumberControlState {
    double value = 0.0;
    std::optional<double> min;
    std::optional<double> max;
    std::optional<double> step;
    [[nodiscard]] bool operator==(const NumberControlState& other) const = default;
};

struct SelectionControlState {
    QStringList selectedValues;
    int selectedIndex = -1;
    [[nodiscard]] bool operator==(const SelectionControlState& other) const = default;
};

struct DateControlState {
    QString isoDate;
    [[nodiscard]] bool operator==(const DateControlState& other) const = default;
};

struct MultiDateControlState {
    QStringList isoDates;
    [[nodiscard]] bool operator==(const MultiDateControlState& other) const = default;
};

struct ColorControlState {
    QString colorHex;
    [[nodiscard]] bool operator==(const ColorControlState& other) const = default;
};

struct ControlState {
    enum class Kind {
        Text,
        Bool,
        Number,
        Selection,
        Date,
        MultiDate,
        Color,
        None,
    };

    using Value = std::variant<
        TextControlState,
        BoolControlState,
        NumberControlState,
        SelectionControlState,
        DateControlState,
        MultiDateControlState,
        ColorControlState,
        NoneControlState>;

    Value value;

    ControlState() : value(TextControlState{}) {}
    explicit ControlState(Value v) : value(std::move(v)) {}

    [[nodiscard]] Kind kind() const;
    [[nodiscard]] ControlStateSchema schema() const;
    [[nodiscard]] static ControlState fromNone();
    [[nodiscard]] static ControlState fromText(
        QString text,
        std::optional<qint32> selectionStart = std::nullopt,
        std::optional<qint32> selectionEnd = std::nullopt);
    [[nodiscard]] static ControlState fromBool(bool val);
    [[nodiscard]] static ControlState fromNumber(
        double val,
        std::optional<double> min = std::nullopt,
        std::optional<double> max = std::nullopt,
        std::optional<double> step = std::nullopt);
    [[nodiscard]] static ControlState fromSelection(QStringList values, int selectedIndex = -1);
    [[nodiscard]] static ControlState fromDate(QString isoDate);
    [[nodiscard]] static ControlState fromMultiDate(QStringList isoDates);
    [[nodiscard]] static ControlState fromColor(QString colorHex);

    [[nodiscard]] std::optional<QString> textValue() const;
    [[nodiscard]] std::optional<bool> boolValue() const;
    [[nodiscard]] std::optional<double> numberValue() const;
    [[nodiscard]] std::optional<SelectionControlState> selectionValue() const;
    [[nodiscard]] std::optional<QString> dateValue() const;
    [[nodiscard]] std::optional<QStringList> multiDateValue() const;
    [[nodiscard]] std::optional<QString> colorValue() const;

    [[nodiscard]] QVariantMap toVariantMap() const;
    [[nodiscard]] bool operator==(const ControlState& other) const = default;
};

struct SubtreeNode {
    NodeId id = kInvalidNodeId;
    NodeKind kind = NodeKind::Element;
    QString tag;
    QString text;
    QMap<QString, QString> attributes;
    std::optional<ControlState> controlState;
    quint32 interactionStates = 0;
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

struct SetControlStateOp {
    NodeId nodeId = kInvalidNodeId;
    ControlState state;
    [[nodiscard]] bool operator==(const SetControlStateOp& other) const = default;
};

struct SetFocusOp {
    std::optional<NodeId> nodeId;
    [[nodiscard]] bool operator==(const SetFocusOp& other) const = default;
};

struct SetInteractionStatesOp {
    NodeId nodeId = kInvalidNodeId;
    quint32 states = 0;
    [[nodiscard]] bool operator==(const SetInteractionStatesOp& other) const = default;
};

struct ScrollToOp {
    NodeId nodeId = kInvalidNodeId;
    double x = 0.0;
    double y = 0.0;
    bool animated = false;
    [[nodiscard]] bool operator==(const ScrollToOp& other) const = default;
};

struct ScrollIntoViewOp {
    NodeId nodeId = kInvalidNodeId;
    ScrollAnchor anchor = ScrollAnchor::Nearest;
    bool animated = false;
    [[nodiscard]] bool operator==(const ScrollIntoViewOp& other) const = default;
};

struct SetResolvedStylesOp {
    NodeId nodeId = kInvalidNodeId;
    std::optional<QStringList> statements;
    [[nodiscard]] bool operator==(const SetResolvedStylesOp& other) const = default;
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
    ClearStylesOp,
    SetControlStateOp,
    SetFocusOp,
    SetInteractionStatesOp,
    ScrollToOp,
    ScrollIntoViewOp,
    SetResolvedStylesOp>;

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
        SetControlState,
        SetFocus,
        SetInteractionStates,
        ScrollTo,
        ScrollIntoView,
        SetResolvedStyles,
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
    [[nodiscard]] static RenderOp setControlState(NodeId nodeId, ControlState state);
    [[nodiscard]] static RenderOp setFocus(std::optional<NodeId> nodeId);
    [[nodiscard]] static RenderOp setInteractionStates(NodeId nodeId, quint32 states);
    [[nodiscard]] static RenderOp scrollTo(NodeId nodeId, double x, double y, bool animated = false);
    [[nodiscard]] static RenderOp scrollIntoView(
        NodeId nodeId,
        ScrollAnchor anchor = ScrollAnchor::Nearest,
        bool animated = false);
    [[nodiscard]] static RenderOp setResolvedStyles(
        NodeId nodeId,
        std::optional<QStringList> statements);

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
    std::optional<QString> inlineData;
    std::optional<QString> fileExtension;

    [[nodiscard]] bool operator==(const FontFaceDescriptor& other) const = default;
};

struct RenderCommit {
    TabId tabId = kInvalidTabId;
    quint64 revision = 0;
    quint64 timestampNs = 0;
    QVector<RenderOp> ops;
    QStringList styleTable;
    QVector<Diagnostic> diagnostics;
    QVector<FontFaceDescriptor> fontFaces;
    QString title;
    QMap<QString, QString> meta;
    bool isLifecycleFallback = false;

    [[nodiscard]] bool operator==(const RenderCommit& other) const = default;
};

enum class ImePhase : quint8 {
    Start = 0,
    Update = 1,
    End = 2,
};

struct InputEvent {
    enum class Kind {
        Activate,
        EditControl,
        CustomEvent,
        FocusChanged,
        Key,
        Ime,
        Hover,
        AttributeMutation,
    };

    TabId tabId = kInvalidTabId;
    NodeId nodeId = kInvalidNodeId;
    Kind kind = Kind::Activate;
    QString eventName;
    std::optional<ControlState> controlState;
    QVariantMap payload;
    bool focused = false;

    // Extended fields for Key, IME, Hover, and $binding AttributeMutation
    QString key;
    QString code;
    bool isDown = false;
    quint32 modifiers = 0;
    ImePhase imePhase = ImePhase::Update;
    QString imeText;
    bool hovering = false;
    QString attributeName;
    std::optional<QString> attributeValue;
    std::optional<QString> detailJson;

    [[nodiscard]] static InputEvent activate(TabId tabId, NodeId nodeId, QString eventName = {});
    [[nodiscard]] static InputEvent editControl(TabId tabId, NodeId nodeId, ControlState state);
    [[nodiscard]] static InputEvent customEvent(
        TabId tabId,
        NodeId nodeId,
        QString eventName,
        QVariantMap payload = {},
        std::optional<QString> detailJson = std::nullopt);
    [[nodiscard]] static InputEvent focusChanged(TabId tabId, NodeId nodeId, bool focused);
    [[nodiscard]] static InputEvent keyEvent(
        TabId tabId,
        std::optional<NodeId> nodeId,
        QString key,
        QString code,
        bool isDown,
        quint32 modifiers = 0);
    [[nodiscard]] static InputEvent imeEvent(TabId tabId, NodeId nodeId, ImePhase phase, QString text);
    [[nodiscard]] static InputEvent hoverEvent(TabId tabId, NodeId nodeId, bool hovering);
    [[nodiscard]] static InputEvent attributeMutation(
        TabId tabId,
        NodeId nodeId,
        QString attributeName,
        std::optional<QString> attributeValue,
        QString eventName,
        std::optional<QString> detailJson = std::nullopt);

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

enum class PresentationHint : quint8 {
    None = 0,
    Push = 1,
    Replace = 2,
    Sheet = 3,
    FullScreenCover = 4,
    PopToRoot = 5,
};

[[nodiscard]] QString toWireString(PresentationHint hint);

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
    PresentationHint presentationHint = PresentationHint::None;
    int entryIndex = 0;
    QString entryKey;
    QString title;
    bool isOffline = false;

    [[nodiscard]] bool operator==(const NavigationEvent& other) const = default;
};

enum class ConnectionState {
    Launch,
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
    Launch = 4,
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
    static constexpr int kSchemaVersion = 1;
    static constexpr qsizetype kMaxOriginCacheBytes = 128 * 1024;
    static constexpr int kMaxCachedOrigins = 32;

    LifecycleTemplateStore();

    // Optional Tier 2 on-disk per-origin JSON cache configuration.
    void enableDiskPersistence(const QString& origin, const QString& cacheDirectory = {});
    void disableDiskPersistence();
    [[nodiscard]] bool isDiskPersistenceEnabled() const { return m_diskPersistenceEnabled; }
    [[nodiscard]] QString persistenceOrigin() const { return m_origin; }
    [[nodiscard]] QString persistenceDirectory() const { return m_cacheDirectory; }
    bool setOrigin(const QString& origin);
    bool flushToDisk();
    bool loadFromDisk();
    [[nodiscard]] QString originCacheFilePath(const QString& origin) const;
    [[nodiscard]] static QString defaultCacheDirectory();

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
    static constexpr std::size_t kKindCount = 5;
    static constexpr std::size_t kindIndex(LifecycleTemplateKind kind) {
        return static_cast<std::size_t>(kind);
    }

    void evictOldOriginsIfNeeded() const;

    std::array<std::optional<LifecycleTemplate>, kKindCount> m_live;
    std::array<std::optional<LifecycleTemplate>, kKindCount> m_persisted;
    std::array<std::optional<LifecycleTemplate>, kKindCount> m_appBundled;
    std::array<LifecycleTemplate, kKindCount> m_builtIn;

    bool m_diskPersistenceEnabled = false;
    QString m_origin;
    QString m_cacheDirectory;
};

// ---- crane-mock v0.2.0 Manifest, DevTools, Env & Geometry Types --------

struct ElementDefinitionSpec {
    QString tagName;
    QStringList observedAttributes;
    bool formAssociated = false;
    ControlStateSchema controlStateSchema = ControlStateSchema::None;
    QString defaultAriaRole;
    QStringList templateSlots;
    bool contextSpecificModifiers = false;
    QStringList jsProperties;
    QStringList jsMethods;
    QStringList dispatchedEvents;

    [[nodiscard]] bool operator==(const ElementDefinitionSpec& other) const = default;
};

struct DialectManifest {
    QString dialect = QString(kDialectName);
    QString contentType = QString(kVmlMediaType);
    QString vssMediaType = QString(kVssMediaType);
    QVector<ElementDefinitionSpec> elements;
    QStringList modifiers;
    QStringList nativeFunctions;
    QStringList capabilityIds;

    [[nodiscard]] bool operator==(const DialectManifest& other) const = default;
};

struct DevToolsOptions {
    bool enabled = true;
    QString host = QStringLiteral("127.0.0.1");
    quint16 port = 9222;
    bool enableMcp = false;
    quint16 mcpPort = 9223;

    [[nodiscard]] bool operator==(const DevToolsOptions& other) const = default;
};

struct DevToolsInfo {
    bool active = false;
    QString inspectorUrl;
    QString frontendUrl;
    QString mcpUrl;
    quint16 port = 0;

    [[nodiscard]] QVariantMap toVariantMap() const;
    [[nodiscard]] bool operator==(const DevToolsInfo& other) const = default;
};

struct CssEnv {
    double safeAreaTop = 0.0;
    double safeAreaBottom = 0.0;
    double safeAreaLeading = 0.0;
    double safeAreaTrailing = 0.0;
    double keyboardInsetBottom = 0.0;
    double preferredTextScale = 1.0;

    [[nodiscard]] bool operator==(const CssEnv& other) const = default;
};

struct UserPreferences {
    quint8 colorScheme = 2; // 0=light, 1=dark, 2=system
    bool reducedMotion = false;
    bool highContrast = false;

    [[nodiscard]] bool operator==(const UserPreferences& other) const = default;
};

struct ViewportMetrics {
    double width = 0.0;
    double height = 0.0;
    double scaleFactor = 1.0;
    double refreshRateHz = 60.0;

    [[nodiscard]] bool operator==(const ViewportMetrics& other) const = default;
};

struct ReachabilityState {
    bool isConnected = true;
    bool isExpensive = false;
    bool isConstrained = false;
    QString interfaceKind = QStringLiteral("other");

    [[nodiscard]] bool operator==(const ReachabilityState& other) const = default;
};

enum class MemoryPressureLevel : quint8 {
    Normal = 0,
    Warning = 1,
    Critical = 2,
};

struct Rect {
    double x = 0.0;
    double y = 0.0;
    double width = 0.0;
    double height = 0.0;

    [[nodiscard]] bool operator==(const Rect& other) const = default;
};

struct ScrollMetrics {
    double offsetX = 0.0;
    double offsetY = 0.0;
    double contentWidth = 0.0;
    double contentHeight = 0.0;
    double viewportWidth = 0.0;
    double viewportHeight = 0.0;

    [[nodiscard]] bool operator==(const ScrollMetrics& other) const = default;
};

} // namespace fyre::bridge

Q_DECLARE_METATYPE(fyre::bridge::RenderCommit)
Q_DECLARE_METATYPE(fyre::bridge::NavigationEvent)
Q_DECLARE_METATYPE(fyre::bridge::DialogRequest)
Q_DECLARE_METATYPE(fyre::bridge::DialogResponse)
Q_DECLARE_METATYPE(fyre::bridge::ConnectionState)
Q_DECLARE_METATYPE(fyre::bridge::ReachabilityState)
Q_DECLARE_METATYPE(fyre::bridge::DevToolsInfo)
