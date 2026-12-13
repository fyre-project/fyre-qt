#pragma once

#include "crane_mock.h"
#include "fyre/bridge/profile.h"
#include "fyre/bridge/types.h"
#include "fyre/bridge/vml_parser.h"
#include "fyre/bridge/vss.h"

#include <QByteArray>
#include <QHash>
#include <QString>
#include <QStringList>
#include <QVector>

#include <cstdint>
#include <optional>
#include <utility>
#include <vector>

namespace fyre::bridge::detail {

inline constexpr uint32_t kWireMagic = CRANE_MOCK_WIRE_MAGIC;
inline constexpr uint32_t kMaxWireListItems = 500'000;
inline constexpr uint32_t kMaxWireStringBytes = 32u * 1024u * 1024u;

struct InteractionBits {
    static constexpr uint32_t kHover = 1u << 0;
    static constexpr uint32_t kActive = 1u << 1;
    static constexpr uint32_t kFocus = 1u << 2;
    static constexpr uint32_t kFocusVisible = 1u << 3;
    static constexpr uint32_t kDisabled = 1u << 4;
    static constexpr uint32_t kChecked = 1u << 5;
};

enum class WireNodeKind : uint8_t {
    Document = 0,
    Element = 1,
    Text = 2,
    Comment = 3,
    DocumentType = 4,
    DocumentFragment = 5,
    Template = 6,
};

struct OwnedCraneBytes {
    crane_owned_bytes_t raw{nullptr, 0};

    OwnedCraneBytes() = default;
    explicit OwnedCraneBytes(crane_owned_bytes_t bytes) noexcept : raw(bytes) {}
    OwnedCraneBytes(const OwnedCraneBytes&) = delete;
    OwnedCraneBytes& operator=(const OwnedCraneBytes&) = delete;

    OwnedCraneBytes(OwnedCraneBytes&& other) noexcept : raw(other.raw) {
        other.raw = {nullptr, 0};
    }

    OwnedCraneBytes& operator=(OwnedCraneBytes&& other) noexcept {
        if (this != &other) {
            reset();
            raw = other.raw;
            other.raw = {nullptr, 0};
        }
        return *this;
    }

    ~OwnedCraneBytes() { reset(); }

    void reset() noexcept {
        if (raw.ptr != nullptr || raw.len != 0) {
            crane_bytes_free(raw);
            raw = {nullptr, 0};
        }
    }

    [[nodiscard]] crane_owned_bytes_t* outPtr() noexcept {
        reset();
        return &raw;
    }

    [[nodiscard]] bool empty() const noexcept { return raw.ptr == nullptr || raw.len == 0; }
    [[nodiscard]] crane_bytes_t view() const noexcept { return {raw.ptr, raw.len}; }
    [[nodiscard]] QString toQString() const {
        if (empty()) {
            return {};
        }
        return QString::fromUtf8(reinterpret_cast<const char*>(raw.ptr), static_cast<qsizetype>(raw.len));
    }
};

[[nodiscard]] inline crane_bytes_t asCraneBytes(const QByteArray& bytes) noexcept {
    if (bytes.isEmpty()) {
        return {nullptr, 0};
    }
    return {reinterpret_cast<const uint8_t*>(bytes.constData()), static_cast<size_t>(bytes.size())};
}

[[nodiscard]] inline crane_bytes_t asCraneBytes(const std::vector<uint8_t>& bytes) noexcept {
    if (bytes.empty()) {
        return {nullptr, 0};
    }
    return {bytes.data(), bytes.size()};
}

[[nodiscard]] inline QString fromCraneBytes(crane_bytes_t bytes) {
    if (bytes.ptr == nullptr || bytes.len == 0) {
        return {};
    }
    return QString::fromUtf8(reinterpret_cast<const char*>(bytes.ptr), static_cast<qsizetype>(bytes.len));
}

struct WireKeyValue {
    QString key;
    QString value;
};

struct WireControlState {
    enum class Tag : uint8_t {
        None = 0,
        Text = 1,
        Checked = 2,
        Selection = 3,
        Numeric = 4,
        Date = 5,
        MultiDate = 6,
        Color = 7,
    };

    Tag tag = Tag::None;
    QString textValue;
    std::optional<int32_t> selectionStart;
    std::optional<int32_t> selectionEnd;
    bool checkedValue = false;
    QStringList listValues;
    double numericValue = 0.0;
    std::optional<double> numericMin;
    std::optional<double> numericMax;
    std::optional<double> numericStep;
};

struct WireSubtreeNode {
    uint64_t id = 0;
    WireNodeKind kind = WireNodeKind::Element;
    QString tagName;
    QString textValue;
    QVector<WireKeyValue> attributes;
    WireControlState controlState;
    uint32_t interactionStates = 0;
    std::optional<QStringList> resolvedStyleStatements;
    QVector<WireSubtreeNode> children;
};

struct WireRenderOp {
    enum class Tag : uint8_t {
        ResetDocument = 0,
        InsertSubtree = 1,
        RemoveNode = 2,
        SetAttribute = 3,
        RemoveAttribute = 4,
        SetText = 5,
        SetControlState = 6,
        SetFocus = 7,
        SetInteractionStates = 8,
        ScrollTo = 9,
        ScrollIntoView = 10,
        SetResolvedStyles = 11,
        SetInternedStyles = 12,
    };

    Tag tag = Tag::RemoveNode;
    uint64_t nodeId = 0;
    uint64_t parentId = 0;
    std::optional<uint64_t> optionalNodeId;
    QString name;
    QString value;
    WireSubtreeNode subtree;
    WireControlState controlState;
    uint32_t interactionStates = 0;
    double scrollX = 0.0;
    double scrollY = 0.0;
    uint8_t scrollAnchor = 0;
    bool animated = false;
    std::optional<QStringList> styleStatements;
    QVector<uint32_t> styleIndices;
};

struct WireRenderCommit {
    uint64_t tabId = 0;
    uint64_t sequence = 0;
    uint64_t timestampNs = 0;
    QStringList styleTable;
    QVector<WireRenderOp> ops;
};

struct WireNavigationEvent {
    uint64_t tabId = 0;
    uint8_t kind = 0;
    QString url;
    std::optional<QString> title;
    int32_t entryIndex = 0;
    QString entryKey;
    uint8_t presentationHint = 0;
};

struct WireNavigationFailure {
    uint64_t tabId = 0;
    QString url;
    QString message;
    std::optional<int32_t> statusCode;
    bool isOffline = false;
};

struct WireConnectionState {
    uint8_t tag = 0; // 0=launch, 1=connecting, 2=connected, 3=disconnected, 4=error
    std::optional<QString> reason;
    WireNavigationFailure failure;
};

struct WireDialogRequest {
    uint64_t id = 0;
    uint64_t tabId = 0;
    uint8_t kind = 0;
    QString message;
    QString defaultText;
};

struct WireDialogResponse {
    bool accepted = false;
    std::optional<QString> text;
};

struct WireFontFacePayload {
    QString family;
    std::optional<QString> sourceUrl;
    uint16_t weight = 400;
    uint8_t style = 0;
    uint8_t display = 2;
    std::optional<QString> data;
    std::optional<QString> fileExtension;
};

struct WireInputEvent {
    enum class Tag : uint8_t {
        Activate = 0,
        EditControl = 1,
        Key = 2,
        Ime = 3,
        Focus = 4,
        Hover = 5,
        CustomEvent = 6,
        AttributeMutation = 7,
    };

    Tag tag = Tag::Activate;
    uint64_t nodeId = 0;
    std::optional<uint64_t> optionalNodeId;
    WireControlState controlState;
    QString key;
    QString code;
    bool flag = false;
    uint32_t modifiers = 0;
    uint8_t imePhase = 0;
    QString name;
    std::optional<QString> value;
    QString eventName;
    std::optional<QString> detailJson;
};

struct WireClientProfile {
    QString dialect;
    QString mediaType;
    QVector<WireKeyValue> params;
};

struct WireDialectCapabilities {
    QString dialect;
    QStringList supportedElements;
    QStringList supportedModifiers;
    bool hasSignatureProbe = false;
};

struct WireUserPreferences {
    uint8_t colorScheme = 2; // 0=light, 1=dark, 2=system
    bool reducedMotion = false;
    bool highContrast = false;
};

struct WireDiagnostic {
    uint8_t severity = 0; // 0=warning, 1=error
    QString message;
};

struct WireVssParsedStylesheet {
    uint32_t itemCount = 0;
    uint32_t totalRules = 0;
    QVector<WireFontFacePayload> fontFaces;
    QVector<WireDiagnostic> diagnostics;
};

struct WireVssInlineStyle {
    QVector<WireKeyValue> customProperties;
    QVector<std::pair<bool, QString>> statements; // true=reset, false=modifier
    QVector<WireDiagnostic> diagnostics;
};

struct WireStylesheetSource {
    QString url;
    std::optional<QString> contentType;
    QString body;
};

struct WireInlineStyleBlock {
    std::optional<QString> mediaType;
    QString body;
};

struct WireVssResolveRequest {
    WireSubtreeNode root;
    QVector<WireStylesheetSource> stylesheets;
    QVector<std::pair<QString, WireStylesheetSource>> registry;
    QVector<WireInlineStyleBlock> inlineBlocks;
    double viewportWidth = 0.0;
    double viewportHeight = 0.0;
    double scaleFactor = 1.0;
    uint8_t colorScheme = 0; // 0=light, 1=dark, 2=system
    bool reducedMotion = false;
    bool highContrast = false;
    std::optional<WireClientProfile> profile;
    WireDialectCapabilities capabilities;
};

struct WireVssResolveResult {
    QStringList styleTable;
    QHash<uint64_t, QVector<uint32_t>> nodeStyleIndices;
    QVector<WireFontFacePayload> fontFaces;
    QVector<WireDiagnostic> diagnostics;
};

struct WireTabHistory {
    int32_t currentIndex = -1;
    int32_t baseIndex = 0;
    QStringList urls;
};

struct WireConsoleMessage {
    uint8_t level = 1;
    QString message;
};

struct WireCssEnv {
    double safeAreaTop = 0.0;
    double safeAreaBottom = 0.0;
    double safeAreaLeading = 0.0;
    double safeAreaTrailing = 0.0;
    double keyboardInsetBottom = 0.0;
    double preferredTextScale = 1.0;
};

struct WireReachabilityState {
    bool isConnected = true;
    bool isExpensive = false;
    bool isConstrained = false;
    QString interfaceKind = QStringLiteral("other");
};

struct WireElementDefinitionSpec {
    QString tagName;
    QStringList observedAttributes;
    bool formAssociated = false;
    uint8_t controlStateSchema = 0;
    QString defaultAriaRole;
    QStringList templateSlots;
    bool contextSpecificModifiers = false;
    QStringList jsProperties;
    QStringList jsMethods;
    QStringList dispatchedEvents;
};

struct WireDialectManifest {
    QString dialect;
    QString contentType;
    QString vssMediaType;
    QVector<WireElementDefinitionSpec> elements;
    QStringList modifiers;
    QStringList nativeFunctions;
    QStringList capabilityIds;
};

struct WireDevToolsOptions {
    bool enabled = true;
    QString host;
    uint16_t port = 0;
    bool enableMcp = false;
    uint16_t mcpPort = 0;
};

struct WireDevToolsInfo {
    bool active = false;
    QString inspectorUrl;
    QString frontendUrl;
    QString mcpUrl;
    uint16_t port = 0;
};

class WireEncoder {
public:
    void writeU8(uint8_t v);
    void writeBool(bool v);
    void writeU16(uint16_t v);
    void writeU32(uint32_t v);
    void writeI32(int32_t v);
    void writeU64(uint64_t v);
    void writeI64(int64_t v);
    void writeF64(double v);
    void writeStr(const QString& s);
    void writeOptStr(const std::optional<QString>& s);
    void writeOptU64(const std::optional<uint64_t>& v);
    void writeOptI32(const std::optional<int32_t>& v);
    void writeOptF64(const std::optional<double>& v);
    void writeStrList(const QStringList& list);
    void writeOptStrList(const std::optional<QStringList>& list);
    void writeKVList(const QVector<WireKeyValue>& list);

    void writeControlState(const WireControlState& cs);
    void writeSubtreeNode(const WireSubtreeNode& root);
    void writeRenderOp(const WireRenderOp& op);
    void writeRenderCommit(const WireRenderCommit& commit);
    void writeNavigationEvent(const WireNavigationEvent& ev);
    void writeNavigationFailure(const WireNavigationFailure& fail);
    void writeConnectionState(const WireConnectionState& state);
    void writeDialogRequest(const WireDialogRequest& req);
    void writeDialogResponse(const WireDialogResponse& resp);
    void writeFontFacePayload(const WireFontFacePayload& ff);
    void writeInputEvent(const WireInputEvent& ev);
    void writeClientProfile(const WireClientProfile& prof);
    void writeDialectCapabilities(const WireDialectCapabilities& caps);
    void writeUserPreferences(const WireUserPreferences& prefs);
    void writeVssResolveRequest(const WireVssResolveRequest& req);
    void writeCssEnv(const WireCssEnv& env);
    void writeReachabilityState(const WireReachabilityState& state);
    void writeElementDefinitionSpec(const WireElementDefinitionSpec& spec);
    void writeDialectManifest(const WireDialectManifest& manifest);
    void writeDevToolsOptions(const WireDevToolsOptions& opts);
    void writeDevToolsInfo(const WireDevToolsInfo& info);

    [[nodiscard]] const std::vector<uint8_t>& bytes() const noexcept { return m_buf; }
    [[nodiscard]] crane_bytes_t view() const noexcept { return asCraneBytes(m_buf); }

private:
    std::vector<uint8_t> m_buf;
};

class WireDecoder {
public:
    explicit WireDecoder(crane_bytes_t bytes) noexcept : m_ptr(bytes.ptr), m_len(bytes.len) {}

    [[nodiscard]] bool readU8(uint8_t& out);
    [[nodiscard]] bool readBool(bool& out);
    [[nodiscard]] bool readU16(uint16_t& out);
    [[nodiscard]] bool readU32(uint32_t& out);
    [[nodiscard]] bool readI32(int32_t& out);
    [[nodiscard]] bool readU64(uint64_t& out);
    [[nodiscard]] bool readF64(double& out);
    [[nodiscard]] bool readStr(QString& out);
    [[nodiscard]] bool readOptStr(std::optional<QString>& out);
    [[nodiscard]] bool readOptU64(std::optional<uint64_t>& out);
    [[nodiscard]] bool readOptI32(std::optional<int32_t>& out);
    [[nodiscard]] bool readOptF64(std::optional<double>& out);
    [[nodiscard]] bool readStrList(QStringList& out);
    [[nodiscard]] bool readOptStrList(std::optional<QStringList>& out);
    [[nodiscard]] bool readKVList(QVector<WireKeyValue>& out);

    [[nodiscard]] bool readControlState(WireControlState& out);
    [[nodiscard]] bool readSubtreeNode(WireSubtreeNode& out);
    [[nodiscard]] bool readRenderOp(WireRenderOp& out);
    [[nodiscard]] bool readRenderCommit(WireRenderCommit& out);
    [[nodiscard]] bool readNavigationEvent(WireNavigationEvent& out);
    [[nodiscard]] bool readNavigationFailure(WireNavigationFailure& out);
    [[nodiscard]] bool readConnectionState(WireConnectionState& out);
    [[nodiscard]] bool readDialogRequest(WireDialogRequest& out);
    [[nodiscard]] bool readDialogResponse(WireDialogResponse& out);
    [[nodiscard]] bool readFontFacePayload(WireFontFacePayload& out);
    [[nodiscard]] bool readInputEvent(WireInputEvent& out);
    [[nodiscard]] bool readClientProfile(WireClientProfile& out);
    [[nodiscard]] bool readVssParsedStylesheet(WireVssParsedStylesheet& out);
    [[nodiscard]] bool readVssInlineStyle(WireVssInlineStyle& out);
    [[nodiscard]] bool readVssResolveResult(WireVssResolveResult& out);
    [[nodiscard]] bool readTabHistory(WireTabHistory& out);
    [[nodiscard]] bool readConsoleMessage(WireConsoleMessage& out);
    [[nodiscard]] bool readElementDefinitionSpec(WireElementDefinitionSpec& out);
    [[nodiscard]] bool readDialectManifest(WireDialectManifest& out);
    [[nodiscard]] bool readDevToolsOptions(WireDevToolsOptions& out);
    [[nodiscard]] bool readDevToolsInfo(WireDevToolsInfo& out);

private:
    const uint8_t* m_ptr = nullptr;
    size_t m_len = 0;
    size_t m_pos = 0;
};

// Conversion & normalization helpers shared across bridge translation units.
[[nodiscard]] WireClientProfile toWireClientProfile(const ClientProfile& profile);
[[nodiscard]] WireUserPreferences toWireUserPreferences(const ClientProfile& profile);
[[nodiscard]] WireUserPreferences toWireUserPreferences(const UserPreferences& prefs);
[[nodiscard]] WireDialectCapabilities toWireDialectCapabilities(const DialectCapabilities& caps);
[[nodiscard]] WireSubtreeNode toWireSubtreeNode(const SubtreeNode& node, const VssEvalState* evalState = nullptr);
[[nodiscard]] SubtreeNode fromWireSubtreeNode(const WireSubtreeNode& node, bool preserveSpaceInherited = false);
[[nodiscard]] FontFaceDescriptor fromWireFontFace(const WireFontFacePayload& payload);
[[nodiscard]] WireControlState toWireControlState(const ControlState& state);
[[nodiscard]] ControlState fromWireControlState(const WireControlState& state);
[[nodiscard]] WireInputEvent toWireInputEvent(const InputEvent& event);
[[nodiscard]] InputEvent fromWireInputEvent(TabId tabId, const WireInputEvent& ev);
[[nodiscard]] WireDialectManifest toWireDialectManifest(const DialectManifest& manifest);
[[nodiscard]] DialectManifest fromWireDialectManifest(const WireDialectManifest& wire);
[[nodiscard]] WireDevToolsOptions toWireDevToolsOptions(const DevToolsOptions& opts);
[[nodiscard]] DevToolsInfo fromWireDevToolsInfo(const WireDevToolsInfo& wire);
[[nodiscard]] WireCssEnv toWireCssEnv(const CssEnv& env);
[[nodiscard]] WireReachabilityState toWireReachabilityState(const ReachabilityState& state);
[[nodiscard]] Diagnostic mapCraneVssDiagnostic(const WireDiagnostic& diag);
[[nodiscard]] QString normalizeUntypedVssAttrCalls(QStringView css);
[[nodiscard]] QString normalizeVmlInlineStyleAttrCalls(QStringView vml);
[[nodiscard]] QString formatProfileScale(double scale);

// Shared VML prolog & envelope extraction helpers (implemented in vml_parser.cpp).
[[nodiscard]] bool validateQtVmlDoctypeProlog(
    QStringView rawInput,
    QString& outDoctype,
    QVector<Diagnostic>& outDiagnostics);
[[nodiscard]] bool extractVmlDocumentFromWire(
    const WireSubtreeNode& wireDoc,
    NodeId nextNodeId,
    const QString& doctype,
    ParsedVmlDocument& outDocument,
    QVector<Diagnostic>& outDiagnostics,
    QHash<NodeId, QStringList>* outResolvedStyles = nullptr);

// Shared C `@supports` probe trampoline for DialectCapabilities* contexts (implemented in vss.cpp).
bool craneSupportsProbeTrampoline(void* ctx, crane_bytes_t modifierStatement);

} // namespace fyre::bridge::detail
