#pragma once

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

class LocalVmlMockHost : public QObject {
    Q_OBJECT

public:
    using RouteHandler = std::function<MockRouteResponse(const ClientProfile&)>;
    using CommitListener = std::function<void(const RenderCommit&)>;
    using NavigationListener = std::function<void(const NavigationEvent&)>;
    using DialogListener = std::function<void(const DialogRequest&)>;
    using DialogResponseHandler = std::function<void(const DialogResponse&)>;
    using InputEventHandler = std::function<void(const InputEvent&)>;
    using ConnectionStateListener = std::function<void(ConnectionState)>;

    explicit LocalVmlMockHost(
        ClientProfile initialProfile = ClientProfile::omarchyDefault(),
        QObject* parent = nullptr);
    ~LocalVmlMockHost() override;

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

    // Lifecycle templates & capabilities
    [[nodiscard]] LifecycleTemplateStore& lifecycleTemplates();
    [[nodiscard]] const LifecycleTemplateStore& lifecycleTemplates() const;

    [[nodiscard]] DialectCapabilities& capabilities();
    [[nodiscard]] const DialectCapabilities& capabilities() const;

    // Client profile & dynamic @media re-evaluation
    [[nodiscard]] ClientProfile clientProfile() const;
    void setClientProfile(const ClientProfile& profile);
    QVector<RenderCommit> syncClientProfile(const ClientProfile& newProfile);

    // Tabs & navigation history
    TabId createTab(const QString& initialPath = {});
    void closeTab(TabId tabId);
    [[nodiscard]] bool hasTab(TabId tabId) const;

    bool navigate(TabId tabId, const QString& path);
    bool goBack(TabId tabId);
    bool goForward(TabId tabId);
    bool reload(TabId tabId);
    bool popToRoot(TabId tabId);

    [[nodiscard]] bool canGoBack(TabId tabId) const;
    [[nodiscard]] bool canGoForward(TabId tabId) const;
    [[nodiscard]] QString currentPath(TabId tabId) const;
    [[nodiscard]] QStringList historyEntries(TabId tabId) const;
    [[nodiscard]] int historyIndex(TabId tabId) const;

    // Live DOM snapshot, atomic ops, and interactive pseudo-states
    [[nodiscard]] std::optional<SubtreeNode> nodeSnapshot(TabId tabId) const;
    [[nodiscard]] std::optional<RenderCommit> lastCommit(TabId tabId) const;
    [[nodiscard]] std::optional<LifecycleTemplate> lastLifecycleTemplate(TabId tabId) const;

    std::optional<RenderCommit> emitOps(TabId tabId, const QVector<RenderOp>& ops);

    std::optional<RenderCommit> setFocusedNode(TabId tabId, std::optional<NodeId> nodeId);
    std::optional<RenderCommit> setHoveredNode(TabId tabId, NodeId nodeId, bool hovered);
    std::optional<RenderCommit> setActiveNode(TabId tabId, NodeId nodeId, bool active);

    // Input event & dialog bridge
    void setInputHandler(InputEventHandler handler);
    void dispatchInputEvent(const InputEvent& event);

    quint64 requestDialog(
        TabId tabId,
        DialogKind kind,
        const QString& title,
        const QString& message,
        const QString& defaultText = {},
        const QString& confirmLabel = {},
        const QString& cancelLabel = {},
        DialogResponseHandler perRequestCallback = {});
    bool respondDialog(const DialogResponse& response);
    [[nodiscard]] QVector<DialogRequest> pendingDialogs(TabId tabId = kInvalidTabId) const;

    // Connection state & listeners
    [[nodiscard]] ConnectionState connectionState() const;

    quint64 addCommitListener(CommitListener listener);
    void removeCommitListener(quint64 token);

    quint64 addNavigationListener(NavigationListener listener);
    void removeNavigationListener(quint64 token);

    quint64 addDialogListener(DialogListener listener);
    void removeDialogListener(quint64 token);

    quint64 addDialogResponseListener(DialogResponseHandler listener);
    void removeDialogResponseListener(quint64 token);

    quint64 addConnectionStateListener(ConnectionStateListener listener);
    void removeConnectionStateListener(quint64 token);

signals:
    void commitReady(const fyre::bridge::RenderCommit& commit);
    void navigationEvent(const fyre::bridge::NavigationEvent& event);
    void dialogRequested(const fyre::bridge::DialogRequest& request);
    void dialogResponded(const fyre::bridge::DialogResponse& response);
    void connectionStateChanged(fyre::bridge::ConnectionState state);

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

    void pushProfileToCraneLocked(const ClientProfile& profile, bool includeViewports);
    void pushCapabilitiesToCraneLocked();
    void onCraneEvent(uint32_t kind, TabId tabId, const uint8_t* ptr, size_t len);

    friend struct CraneEventTrampoline;

    void setConnectionStateLocked(ConnectionState nextState);
    void notifyCommit(const RenderCommit& commit);
    void notifyNavigation(const NavigationEvent& event);
    void notifyDialogRequest(const DialogRequest& request);
    void notifyDialogResponse(const DialogResponse& response, DialogResponseHandler perRequestCallback);
    void notifyConnectionState(ConnectionState state);

    mutable QRecursiveMutex m_mutex;
    crane_mock_host* m_craneHost = nullptr;
    CapturedEvents* m_capture = nullptr;
    ClientProfile m_profile;
    DialectCapabilities m_capabilities;
    LifecycleTemplateStore m_lifecycleTemplates;
    ConnectionState m_connectionState = ConnectionState::Connected;

    QHash<QString, RouteHandler> m_routes;
    QHash<QString, int> m_statusOverrides;
    QHash<QString, CachedEntry> m_cache;

    QHash<TabId, TabState> m_tabs;

    quint64 m_nextDialogId = 1;
    QHash<quint64, PendingDialog> m_pendingDialogs;

    InputEventHandler m_inputHandler;

    quint64 m_nextListenerToken = 1;
    QHash<quint64, CommitListener> m_commitListeners;
    QHash<quint64, NavigationListener> m_navigationListeners;
    QHash<quint64, DialogListener> m_dialogListeners;
    QHash<quint64, DialogResponseHandler> m_dialogResponseListeners;
    QHash<quint64, ConnectionStateListener> m_connectionStateListeners;
};

} // namespace fyre::bridge
