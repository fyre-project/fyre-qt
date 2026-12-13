#pragma once

#include "fyre/bridge/engine_host.h"
#include "fyre/bridge/geometry.h"
#include "fyre/bridge/profile.h"
#include "fyre/bridge/types.h"
#include "fyre/bridge/vml_parser.h"
#include "fyre/bridge/vss.h"

#include <QHash>
#include <QObject>
#include <QRecursiveMutex>
#include <QString>
#include <QStringList>
#include <QVector>

#include <functional>
#include <optional>

struct crane_mock_host;

namespace fyre::bridge {

struct MockRouteResponse {
    int statusCode = 200;
    QString contentType = QString(kVmlMediaType);
    QString body;
    bool cacheable = true;

    [[nodiscard]] static MockRouteResponse ok(
        QString vmlBody,
        QString contentType = QString(kVmlMediaType),
        bool cacheable = true);
    [[nodiscard]] static MockRouteResponse notFound(QString body = {});
    [[nodiscard]] static MockRouteResponse serviceUnavailable(QString body = {});
    [[nodiscard]] static MockRouteResponse error(int statusCode, QString body = {});
};

class LocalVmlMockHost : public FyreEngineHost {
    Q_OBJECT

public:
    using RouteHandler = std::function<MockRouteResponse(const ClientProfile&)>;

    explicit LocalVmlMockHost(
        ClientProfile initialProfile = ClientProfile::omarchyDefault(),
        QObject* parent = nullptr);
    ~LocalVmlMockHost() override;

    // Lifecycle
    bool start() override;
    void shutdown() override;
    [[nodiscard]] bool isStarted() const override;
    [[nodiscard]] bool isShutdown() const override;

    // Route & stylesheet registration
    void registerRoute(const QString& path, RouteHandler handler);
    void registerStaticRoute(
        const QString& path,
        const QString& vmlBody,
        int statusCode = 200,
        bool cacheable = true);
    void unregisterRoute(const QString& path);

    void registerStylesheet(const QString& path, const QString& contentType, const QString& body);
    void unregisterStylesheet(const QString& path);

    // Offline, PWA cache, and fault simulation
    void setSimulatedOffline(bool offline);
    [[nodiscard]] bool isSimulatedOffline() const;

    void setSimulatedStatusOverride(const QString& path, int statusCode);
    void clearSimulatedStatusOverride(const QString& path);
    void clearAllSimulatedStatusOverrides();

    void markCachedRoute(
        const QString& path,
        const QString& vmlBody,
        const QString& contentType = QString(kVmlMediaType));
    [[nodiscard]] bool isRouteCached(const QString& path) const;
    void clearCache();

    // Lifecycle templates, geometry & capabilities
    [[nodiscard]] GeometrySnapshot& geometry() override { return m_geometry; }
    [[nodiscard]] const GeometrySnapshot& geometry() const override { return m_geometry; }

    [[nodiscard]] LifecycleTemplateStore& lifecycleTemplates() override;
    [[nodiscard]] const LifecycleTemplateStore& lifecycleTemplates() const override;

    [[nodiscard]] DialectCapabilities& capabilities() override;
    [[nodiscard]] const DialectCapabilities& capabilities() const override;
    void syncDialectCapabilities() override;

    // Client profile & dynamic @media re-evaluation
    [[nodiscard]] ClientProfile clientProfile() const override;
    void setClientProfile(const ClientProfile& profile) override;
    QVector<RenderCommit> syncClientProfile(const ClientProfile& newProfile) override;

    void setViewport(TabId tabId, const ViewportMetrics& metrics) override;
    void setCssEnv(TabId tabId, const CssEnv& env) override;
    void setPreferences(const UserPreferences& prefs) override;
    void setVisibility(TabId tabId, bool visible) override;
    void setNetworkReachability(const ReachabilityState& state) override;
    void notifyLayoutUpdated(TabId tabId) override;
    void notifyMemoryPressure(MemoryPressureLevel level) override;
    void flushStorage() override;

    // Dialect manifest, capabilities, native functions & DevTools
    bool registerDialectManifest(const DialectManifest& manifest) override;
    [[nodiscard]] std::optional<DialectManifest> queryDialectManifest() const override;
    [[nodiscard]] QString dialectManifestToJson(const DialectManifest& manifest) const override;

    void registerCapabilityId(const QString& capabilityId) override;
    void unregisterCapabilityId(const QString& capabilityId) override;
    [[nodiscard]] QStringList registeredCapabilityIds() const override;
    void setCapabilityHook(CapabilityInvokeHandler handler) override;
    std::optional<QString> invokeCapability(
        const QString& capabilityId,
        const QString& method,
        const QString& payloadJson) override;

    void setNativeFunctionHook(NativeFunctionHandler handler) override;
    std::optional<QString> invokeNativeFunction(
        TabId tabId,
        NodeId nodeId,
        const QString& functionName,
        const QString& argumentJson) override;

    std::optional<DevToolsInfo> startDevTools(const DevToolsOptions& options) override;
    void stopDevTools() override;
    [[nodiscard]] std::optional<DevToolsInfo> queryDevToolsInfo() const override;

    // Tabs & navigation history
    TabId createTab(const QString& initialPath = {}) override;
    void closeTab(TabId tabId) override;
    [[nodiscard]] bool hasTab(TabId tabId) const override;
    [[nodiscard]] QVector<TabId> openTabIds() const override;

    bool navigate(TabId tabId, const QString& path) override;
    bool navigateWithHint(TabId tabId, const QString& path, PresentationHint hint);
    bool goBack(TabId tabId) override;
    bool goForward(TabId tabId) override;
    bool goHistory(TabId tabId, qint64 delta) override;
    bool reload(TabId tabId) override;
    bool popToRoot(TabId tabId) override;
    bool requestResync(TabId tabId) override;

    [[nodiscard]] bool canGoBack(TabId tabId) const override;
    [[nodiscard]] bool canGoForward(TabId tabId) const override;
    [[nodiscard]] QString currentPath(TabId tabId) const override;
    [[nodiscard]] QStringList historyEntries(TabId tabId) const override;
    [[nodiscard]] int historyIndex(TabId tabId) const override;

    // Live DOM snapshot, atomic ops, and interactive pseudo-states
    [[nodiscard]] std::optional<SubtreeNode> nodeSnapshot(TabId tabId) const override;
    [[nodiscard]] std::optional<RenderCommit> lastCommit(TabId tabId) const override;
    [[nodiscard]] std::optional<LifecycleTemplate> lastLifecycleTemplate(TabId tabId) const override;

    std::optional<RenderCommit> emitOps(TabId tabId, const QVector<RenderOp>& ops) override;
    std::optional<RenderCommit> emitOpsWithSequence(
        TabId tabId,
        const QVector<RenderOp>& ops,
        quint64 explicitSequence);

    std::optional<RenderCommit> setFocusedNode(TabId tabId, std::optional<NodeId> nodeId) override;
    std::optional<RenderCommit> setHoveredNode(TabId tabId, NodeId nodeId, bool hovered) override;
    std::optional<RenderCommit> setActiveNode(TabId tabId, NodeId nodeId, bool active) override;

    // Input event & dialog bridge
    void setInputHandler(InputEventHandler handler) override;
    void dispatchInputEvent(const InputEvent& event) override;

    quint64 requestDialog(
        TabId tabId,
        DialogKind kind,
        const QString& title,
        const QString& message,
        const QString& defaultText = {},
        const QString& confirmLabel = {},
        const QString& cancelLabel = {},
        DialogResponseHandler perRequestCallback = {});
    bool respondDialog(const DialogResponse& response) override;
    [[nodiscard]] QVector<DialogRequest> pendingDialogs(TabId tabId = kInvalidTabId) const override;

    // Telemetry / test introspection
    [[nodiscard]] int resyncRequestCount() const;
    [[nodiscard]] int flushStorageCount() const;
    [[nodiscard]] QVector<MemoryPressureLevel> recordedMemoryPressure() const;
    [[nodiscard]] QVector<ReachabilityState> recordedReachability() const;

    // Connection state & listeners
    [[nodiscard]] ConnectionState connectionState() const override;
    void simulateConnectionState(TabId tabId, ConnectionState state, const QString& reason = {});

    quint64 addCommitListener(CommitListener listener) override;
    void removeCommitListener(quint64 token) override;

    quint64 addNavigationListener(NavigationListener listener) override;
    void removeNavigationListener(quint64 token) override;

    quint64 addDialogListener(DialogListener listener) override;
    void removeDialogListener(quint64 token) override;

    quint64 addDialogResponseListener(DialogResponseHandler listener) override;
    void removeDialogResponseListener(quint64 token) override;

    quint64 addConnectionStateListener(ConnectionStateListener listener) override;
    void removeConnectionStateListener(quint64 token) override;

private:
    struct CachedEntry {
        QString contentType;
        QString body;
    };

    struct PendingDialog {
        DialogRequest request;
        DialogResponseHandler callback;
    };

    struct TabState {
        TabId id = kInvalidTabId;
        QStringList history;
        int historyIndex = -1;
        quint64 revision = 0;
        std::optional<SubtreeNode> root;
        QHash<NodeId, SubtreeNode> detachedNodes;
        QVector<FontFaceDescriptor> headFontFaces;
        QString title;
        QMap<QString, QString> meta;
        QHash<NodeId, QStringList> resolvedModifiersByNode;
        VssEvalState evalState;
        std::optional<RenderCommit> lastCommit;
        std::optional<LifecycleTemplate> lastLifecycleTemplate;
    };

    struct CapturedEvents;
    class CaptureGuard;

    bool loadPathIntoTab(TabId tabId, const QString& path, uint8_t presentationHint = 0);
    bool renderDocumentIntoTab(
        TabState& tab,
        const QString& vmlBody,
        const QString& path,
        int statusCode,
        bool fromCache,
        uint8_t presentationHint = 0);
    void renderLifecycleFallbackIntoTab(
        TabState& tab,
        LifecycleTemplateKind kind,
        const QString& path,
        int statusCode,
        const QString& errorMessage);
    std::optional<RenderCommit> commitCapturedStyleDiff(
        TabState& tab,
        const CapturedEvents& captured,
        bool forceEmit = false);
    std::optional<RenderCommit> emitOpsImpl(
        TabId tabId,
        const QVector<RenderOp>& ops,
        std::optional<quint64> explicitSequence);

    void pushProfileToCraneLocked(const ClientProfile& profile, bool includeViewports);
    void pushCapabilitiesToCraneLocked();
    void onCraneEvent(uint32_t kind, TabId tabId, const uint8_t* ptr, size_t len);
    QString onCapabilityInvoke(const QString& capId, const QString& method, const QString& payloadJson);
    QString onNativeFunctionInvoke(TabId tabId, NodeId nodeId, const QString& fnName, const QString& argJson);

    friend struct CraneEventTrampoline;

    void setConnectionStateLocked(ConnectionState nextState);
    void notifyCommit(const RenderCommit& commit);
    void notifyNavigation(const NavigationEvent& event);
    void notifyDialogRequest(const DialogRequest& request);
    void notifyDialogResponse(const DialogResponse& response, DialogResponseHandler perRequestCallback);
    void notifyConnectionState(ConnectionState state);

    mutable QRecursiveMutex m_mutex;
    crane_mock_host* m_craneHost = nullptr;
    bool m_started = false;
    bool m_shutdown = false;
    CapturedEvents* m_capture = nullptr;
    ClientProfile m_profile;
    DialectCapabilities m_capabilities;
    LifecycleTemplateStore m_lifecycleTemplates;
    GeometrySnapshot m_geometry;
    ConnectionState m_connectionState = ConnectionState::Connected;

    QHash<QString, RouteHandler> m_routes;
    QHash<QString, int> m_statusOverrides;
    QHash<QString, CachedEntry> m_cache;

    QHash<TabId, TabState> m_tabs;

    quint64 m_nextDialogId = 1;
    QHash<quint64, PendingDialog> m_pendingDialogs;

    InputEventHandler m_inputHandler;
    CapabilityInvokeHandler m_capabilityHook;
    NativeFunctionHandler m_nativeFunctionHook;

    int m_resyncRequestCount = 0;
    int m_flushStorageCount = 0;
    QVector<MemoryPressureLevel> m_recordedMemoryPressure;
    QVector<ReachabilityState> m_recordedReachability;

    quint64 m_nextListenerToken = 1;
    QHash<quint64, CommitListener> m_commitListeners;
    QHash<quint64, NavigationListener> m_navigationListeners;
    QHash<quint64, DialogListener> m_dialogListeners;
    QHash<quint64, DialogResponseHandler> m_dialogResponseListeners;
    QHash<quint64, ConnectionStateListener> m_connectionStateListeners;
};

class ProgrammaticMockHost : public FyreEngineHost {
    Q_OBJECT

public:
    explicit ProgrammaticMockHost(
        ClientProfile initialProfile = ClientProfile::omarchyDefault(),
        QObject* parent = nullptr);
    ~ProgrammaticMockHost() override;

    // Lifecycle
    bool start() override;
    void shutdown() override;
    [[nodiscard]] bool isStarted() const override;
    [[nodiscard]] bool isShutdown() const override;

    // Programmatic direct emission API (backed by CRANE_HOST_MODE_PROGRAMMATIC)
    std::optional<RenderCommit> loadVml(
        TabId tabId,
        const QString& url,
        const QString& vml,
        PresentationHint hint = PresentationHint::None);
    NodeId allocateNodeIds(TabId tabId, quint64 count);
    void emitCommit(const RenderCommit& commit);
    std::optional<RenderCommit> emitOpsWithSequence(
        TabId tabId,
        const QVector<RenderOp>& ops,
        std::optional<quint64> explicitSequence = std::nullopt);
    void emitNavigation(const NavigationEvent& event);
    void emitNavigationFailure(
        TabId tabId,
        const QString& url,
        const QString& message,
        std::optional<int> statusCode = std::nullopt,
        bool isOffline = false);
    quint64 emitDialog(
        TabId tabId,
        DialogKind kind,
        const QString& title,
        const QString& message,
        const QString& defaultText = {},
        const QString& confirmLabel = {},
        const QString& cancelLabel = {});
    void emitConsole(quint8 level, const QString& message);
    void emitFontFace(const FontFaceDescriptor& fontFace);
    void simulateConnectionState(TabId tabId, ConnectionState state, const QString& reason = {});

    // Recorded test assertions
    [[nodiscard]] QVector<InputEvent> recordedInputs() const;
    [[nodiscard]] QVector<DialogResponse> recordedDialogResponses() const;
    [[nodiscard]] QVector<MemoryPressureLevel> recordedMemoryPressure() const;
    [[nodiscard]] QVector<ReachabilityState> recordedReachability() const;
    [[nodiscard]] int resyncRequestCount() const;
    [[nodiscard]] int flushStorageCount() const;

    // FyreEngineHost interface
    TabId createTab(const QString& initialPath = {}) override;
    void closeTab(TabId tabId) override;
    [[nodiscard]] bool hasTab(TabId tabId) const override;
    [[nodiscard]] QVector<TabId> openTabIds() const override;

    bool navigate(TabId tabId, const QString& path) override;
    bool goBack(TabId tabId) override;
    bool goForward(TabId tabId) override;
    bool goHistory(TabId tabId, qint64 delta) override;
    bool reload(TabId tabId) override;
    bool popToRoot(TabId tabId) override;
    bool requestResync(TabId tabId) override;

    [[nodiscard]] bool canGoBack(TabId tabId) const override;
    [[nodiscard]] bool canGoForward(TabId tabId) const override;
    [[nodiscard]] QString currentPath(TabId tabId) const override;
    [[nodiscard]] QStringList historyEntries(TabId tabId) const override;
    [[nodiscard]] int historyIndex(TabId tabId) const override;

    [[nodiscard]] std::optional<SubtreeNode> nodeSnapshot(TabId tabId) const override;
    [[nodiscard]] std::optional<RenderCommit> lastCommit(TabId tabId) const override;
    [[nodiscard]] std::optional<LifecycleTemplate> lastLifecycleTemplate(TabId tabId) const override;
    std::optional<RenderCommit> emitOps(TabId tabId, const QVector<RenderOp>& ops) override;

    std::optional<RenderCommit> setFocusedNode(TabId tabId, std::optional<NodeId> nodeId) override;
    std::optional<RenderCommit> setHoveredNode(TabId tabId, NodeId nodeId, bool hovered) override;
    std::optional<RenderCommit> setActiveNode(TabId tabId, NodeId nodeId, bool active) override;

    void setInputHandler(InputEventHandler handler) override;
    void dispatchInputEvent(const InputEvent& event) override;
    bool respondDialog(const DialogResponse& response) override;
    [[nodiscard]] QVector<DialogRequest> pendingDialogs(TabId tabId = kInvalidTabId) const override;

    [[nodiscard]] ClientProfile clientProfile() const override;
    void setClientProfile(const ClientProfile& profile) override;
    QVector<RenderCommit> syncClientProfile(const ClientProfile& newProfile) override;

    void setViewport(TabId tabId, const ViewportMetrics& metrics) override;
    void setCssEnv(TabId tabId, const CssEnv& env) override;
    void setPreferences(const UserPreferences& prefs) override;
    void setVisibility(TabId tabId, bool visible) override;
    void setNetworkReachability(const ReachabilityState& state) override;
    void notifyLayoutUpdated(TabId tabId) override;
    void notifyMemoryPressure(MemoryPressureLevel level) override;
    void flushStorage() override;

    bool registerDialectManifest(const DialectManifest& manifest) override;
    [[nodiscard]] std::optional<DialectManifest> queryDialectManifest() const override;
    [[nodiscard]] QString dialectManifestToJson(const DialectManifest& manifest) const override;

    void registerCapabilityId(const QString& capabilityId) override;
    void unregisterCapabilityId(const QString& capabilityId) override;
    [[nodiscard]] QStringList registeredCapabilityIds() const override;
    void setCapabilityHook(CapabilityInvokeHandler handler) override;
    std::optional<QString> invokeCapability(
        const QString& capabilityId,
        const QString& method,
        const QString& payloadJson) override;

    void setNativeFunctionHook(NativeFunctionHandler handler) override;
    std::optional<QString> invokeNativeFunction(
        TabId tabId,
        NodeId nodeId,
        const QString& functionName,
        const QString& argumentJson) override;

    std::optional<DevToolsInfo> startDevTools(const DevToolsOptions& options) override;
    void stopDevTools() override;
    [[nodiscard]] std::optional<DevToolsInfo> queryDevToolsInfo() const override;

    [[nodiscard]] ConnectionState connectionState() const override;
    [[nodiscard]] GeometrySnapshot& geometry() override { return m_geometry; }
    [[nodiscard]] const GeometrySnapshot& geometry() const override { return m_geometry; }
    [[nodiscard]] LifecycleTemplateStore& lifecycleTemplates() override { return m_lifecycleTemplates; }
    [[nodiscard]] const LifecycleTemplateStore& lifecycleTemplates() const override { return m_lifecycleTemplates; }
    [[nodiscard]] DialectCapabilities& capabilities() override { return m_capabilities; }
    [[nodiscard]] const DialectCapabilities& capabilities() const override { return m_capabilities; }
    void syncDialectCapabilities() override;

    quint64 addCommitListener(CommitListener listener) override;
    void removeCommitListener(quint64 token) override;
    quint64 addNavigationListener(NavigationListener listener) override;
    void removeNavigationListener(quint64 token) override;
    quint64 addDialogListener(DialogListener listener) override;
    void removeDialogListener(quint64 token) override;
    quint64 addDialogResponseListener(DialogResponseHandler listener) override;
    void removeDialogResponseListener(quint64 token) override;
    quint64 addConnectionStateListener(ConnectionStateListener listener) override;
    void removeConnectionStateListener(quint64 token) override;

private:
    struct TabState {
        TabId id = kInvalidTabId;
        QStringList history;
        int historyIndex = -1;
        quint64 revision = 0;
        std::optional<SubtreeNode> root;
        std::optional<RenderCommit> lastCommit;
        std::optional<LifecycleTemplate> lastLifecycleTemplate;
    };

    void onCraneEvent(uint32_t kind, TabId tabId, const uint8_t* ptr, size_t len);
    QString onCapabilityInvoke(const QString& capId, const QString& method, const QString& payloadJson);
    QString onNativeFunctionInvoke(TabId tabId, NodeId nodeId, const QString& fnName, const QString& argJson);

    friend struct ProgrammaticCraneTrampoline;

    void notifyCommit(const RenderCommit& commit);
    void notifyNavigation(const NavigationEvent& event);
    void notifyDialogRequest(const DialogRequest& request);
    void notifyDialogResponse(const DialogResponse& response);
    void notifyConnectionState(ConnectionState state);

    mutable QRecursiveMutex m_mutex;
    crane_mock_host* m_craneHost = nullptr;
    bool m_started = false;
    bool m_shutdown = false;
    ClientProfile m_profile;
    DialectCapabilities m_capabilities;
    LifecycleTemplateStore m_lifecycleTemplates;
    GeometrySnapshot m_geometry;
    ConnectionState m_connectionState = ConnectionState::Connected;

    QHash<TabId, TabState> m_tabs;
    quint64 m_nextDialogId = 1;
    QHash<quint64, DialogRequest> m_pendingDialogs;
    QVector<InputEvent> m_recordedInputs;
    QVector<DialogResponse> m_recordedDialogResponses;
    QVector<MemoryPressureLevel> m_recordedMemoryPressure;
    QVector<ReachabilityState> m_recordedReachability;
    int m_resyncRequestCount = 0;
    int m_flushStorageCount = 0;

    InputEventHandler m_inputHandler;
    CapabilityInvokeHandler m_capabilityHook;
    NativeFunctionHandler m_nativeFunctionHook;

    quint64 m_nextListenerToken = 1;
    QHash<quint64, CommitListener> m_commitListeners;
    QHash<quint64, NavigationListener> m_navigationListeners;
    QHash<quint64, DialogListener> m_dialogListeners;
    QHash<quint64, DialogResponseHandler> m_dialogResponseListeners;
    QHash<quint64, ConnectionStateListener> m_connectionStateListeners;
};

} // namespace fyre::bridge
