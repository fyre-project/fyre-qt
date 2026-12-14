#pragma once

#include "fyre/qt/fyre_capabilities.h"
#include "fyre/qt/fyre_element_registry.h"
#include "fyre/qt/fyre_environment.h"
#include "fyre/qt/fyre_font_registry.h"
#include "fyre/qt/fyre_image_loader.h"
#include "fyre/qt/fyre_navigation.h"
#include "fyre/qt/fyre_network_monitor.h"
#include "fyre/qt/fyre_qt_types.h"
#include "fyre/qt/fyre_store.h"
#include "fyre/qt/fyre_theme.h"
#include "fyre/qt/fyre_window_coordinator.h"

#include <QHash>
#include <QObject>
#include <QPointer>
#include <QQmlEngine>
#include <QString>
#include <QStringList>
#include <QVariant>
#include <QVariantList>
#include <QVariantMap>

#include <deque>
#include <functional>
#include <memory>
#include <optional>

class QTimer;

namespace fyre::qt {

void initFyreQtResources();

class FyreTabSession : public QObject {
    Q_OBJECT

    // Lossless decimal string 64-bit IDs for QML (NEVER JS Number!)
    Q_PROPERTY(QString tabId READ tabId CONSTANT)
    Q_PROPERTY(QString rootNodeId READ rootNodeId NOTIFY stateChanged)
    Q_PROPERTY(quint64 rootGeneration READ rootGeneration NOTIFY stateChanged)
    Q_PROPERTY(quint64 dataVersion READ dataVersion NOTIFY stateChanged)
    Q_PROPERTY(QVariantMap rootNodeVariant READ rootNodeVariant NOTIFY stateChanged)
    Q_PROPERTY(int nodeCount READ nodeCount NOTIFY stateChanged)
    Q_PROPERTY(int diagnosticCount READ diagnosticCount NOTIFY stateChanged)
    Q_PROPERTY(QVariantList diagnosticsVariant READ diagnosticsVariant NOTIFY stateChanged)
    Q_PROPERTY(quint64 revision READ revision NOTIFY stateChanged)
    Q_PROPERTY(QString pageTitle READ pageTitle NOTIFY stateChanged)
    Q_PROPERTY(QString currentUrl READ currentUrl NOTIFY navigationStateChanged)
    Q_PROPERTY(int historyDepth READ historyDepth NOTIFY navigationStateChanged)
    Q_PROPERTY(bool canGoBack READ canGoBack NOTIFY navigationStateChanged)
    Q_PROPERTY(bool canGoForward READ canGoForward NOTIFY navigationStateChanged)
    Q_PROPERTY(QString connectionState READ connectionState NOTIFY connectionStateChanged)
    Q_PROPERTY(bool isOffline READ isOffline NOTIFY connectionStateChanged)
    Q_PROPERTY(QVariantMap activeDialog READ activeDialog NOTIFY activeDialogChanged)
    Q_PROPERTY(int pendingDialogCount READ pendingDialogCount NOTIFY activeDialogChanged)
    Q_PROPERTY(QVariantList pendingDialogs READ pendingDialogs NOTIFY activeDialogChanged)
    Q_PROPERTY(QVariantMap lifecycleTemplateVariant READ lifecycleTemplateVariant NOTIFY lifecycleChanged)
    Q_PROPERTY(double lastCommitMs READ lastCommitMs NOTIFY stateChanged)
    Q_PROPERTY(FyreNavigationCoordinator* navigation READ navigation CONSTANT)
    Q_PROPERTY(QString focusedNodeId READ focusedNodeId NOTIFY focusChanged)
    Q_PROPERTY(QVariantMap latestScrollCommand READ latestScrollCommand NOTIFY scrollCommandChanged)
    Q_PROPERTY(bool reducedMotion READ reducedMotion NOTIFY environmentChanged)
    Q_PROPERTY(FyreImageLoader* imageLoader READ imageLoader CONSTANT)

public:
    explicit FyreTabSession(
        fyre::bridge::FyreEngineHost* host,
        fyre::bridge::TabId tabId,
        FyreFontRegistry* fontRegistry,
        fyre::bridge::LifecycleTemplateStore* lifecycleStore,
        FyreElementRegistry* elementRegistry = nullptr,
        FyreImageLoader* imageLoader = nullptr,
        QObject* parent = nullptr);
    ~FyreTabSession() override;

    // String-encoded IDs for QML
    [[nodiscard]] QString tabId() const { return tabIdToString(m_tabId); }
    [[nodiscard]] QString rootNodeId() const;
    [[nodiscard]] QString focusedNodeId() const;

    // Raw 64-bit IDs for C++
    [[nodiscard]] fyre::bridge::TabId rawTabId() const { return m_tabId; }
    [[nodiscard]] fyre::bridge::NodeId rawRootNodeId() const;
    [[nodiscard]] fyre::bridge::NodeId rawFocusedNodeId() const;

    [[nodiscard]] quint64 rootGeneration() const { return m_rootGeneration; }
    [[nodiscard]] quint64 dataVersion() const { return m_dataVersion; }
    [[nodiscard]] QVariantMap rootNodeVariant() const;
    [[nodiscard]] int nodeCount() const { return m_store.nodeCount(); }
    [[nodiscard]] int diagnosticCount() const { return static_cast<int>(m_store.diagnostics().size()); }
    [[nodiscard]] QVariantList diagnosticsVariant() const;
    [[nodiscard]] quint64 revision() const { return m_store.revision(); }
    [[nodiscard]] QString pageTitle() const { return m_pageTitle.isEmpty() ? m_store.title() : m_pageTitle; }
    [[nodiscard]] QString currentUrl() const { return m_currentUrl; }
    [[nodiscard]] int historyDepth() const;
    [[nodiscard]] bool canGoBack() const;
    [[nodiscard]] bool canGoForward() const;
    [[nodiscard]] QStringList historyEntries() const;
    [[nodiscard]] int historyIndex() const;
    [[nodiscard]] QString connectionState() const;
    [[nodiscard]] bool isOffline() const;
    [[nodiscard]] QVariantMap activeDialog() const { return m_activeDialog; }
    [[nodiscard]] int pendingDialogCount() const { return static_cast<int>(m_pendingDialogs.size()); }
    [[nodiscard]] QVariantList pendingDialogs() const { return m_pendingDialogs; }
    [[nodiscard]] QVariantMap lifecycleTemplateVariant() const { return m_lifecycleTemplateVariant; }
    [[nodiscard]] double lastCommitMs() const { return m_lastCommitMs; }
    [[nodiscard]] FyreNavigationCoordinator* navigation() const { return m_navigation; }
    [[nodiscard]] QVariantMap latestScrollCommand() const { return m_latestScrollCommand; }
    [[nodiscard]] bool reducedMotion() const { return m_reducedMotion; }
    [[nodiscard]] FyreImageLoader* imageLoader() const { return m_imageLoader.data(); }

    [[nodiscard]] FyreStore& store() { return m_store; }
    [[nodiscard]] const FyreStore& store() const { return m_store; }
    [[nodiscard]] const fyre::bridge::GeometrySnapshot& geometry() const { return *m_geometry; }
    [[nodiscard]] fyre::bridge::GeometrySnapshot& geometry() { return *m_geometry; }
    [[nodiscard]] FyreFontRegistry* fontRegistry() const { return m_fontRegistry.data(); }
    [[nodiscard]] fyre::bridge::FyreEngineHost* host() const { return m_host; }

    void setEnvironmentMonitor(FyreEnvironmentMonitor* envMonitor) { m_envMonitor = envMonitor; }
    void setActiveTabFlag(bool active);
    void setLifecycleActionHandler(std::function<void(const QString&)> handler);
    void setReducedMotion(bool reduced);
    void setNetworkOffline(bool offline);
    void applyCommit(const fyre::bridge::RenderCommit& commit);
    void handleHostNavigation(const fyre::bridge::NavigationEvent& event);
    void handleHostNavigationFailure(const fyre::bridge::NavigationFailure& failure);
    void handleHostDialogRequest(const fyre::bridge::DialogRequest& request);
    void handleHostConnectionState(const fyre::bridge::ConnectionState& state);
    void handleHostFontFace(const fyre::bridge::FontFacePayload& fontFace);
    void refreshFromStore();
    void shrinkForMemoryPressure(bool aggressive = false);

    // Scoped per-node proxy for O(changed_nodes) QML reactivity & ListView virtualization
    Q_INVOKABLE fyre::qt::FyreNodeProxy* nodeProxy(const QString& nodeId);
    [[nodiscard]] FyreNodeProxy* nodeProxy(fyre::bridge::NodeId nodeId);

    // QML-invokable slots accepting lossless decimal string nodeId
    Q_INVOKABLE QVariantMap nodeVariant(const QString& nodeId) const;
    Q_INVOKABLE QStringList childIds(const QString& nodeId) const;
    Q_INVOKABLE void activate(const QString& nodeId);
    Q_INVOKABLE void editControl(const QString& nodeId, const QString& kind, const QVariant& value);
    Q_INVOKABLE void dispatchCustomEvent(
        const QString& nodeId,
        const QString& name,
        const QVariantMap& payload = {});
    Q_INVOKABLE bool dispatchCustomEventJson(
        const QString& nodeId,
        const QString& name,
        const QString& detailJson);
    Q_INVOKABLE void dispatchKeyEvent(
        const QString& nodeId,
        const QString& key,
        const QString& code,
        bool isDown,
        quint32 modifiers = 0);
    Q_INVOKABLE void dispatchImeEvent(
        const QString& nodeId,
        const QString& phase,
        const QString& text);
    Q_INVOKABLE void setFocus(const QString& nodeId, bool focused);
    Q_INVOKABLE void setHover(const QString& nodeId, bool hovered);
    Q_INVOKABLE void respondDialog(bool accepted, const QString& text = {});
    Q_INVOKABLE void triggerLifecycleAction(const QString& action);
    Q_INVOKABLE void navigate(const QString& path);
    Q_INVOKABLE void goBack();
    Q_INVOKABLE void goForward();
    Q_INVOKABLE bool goHistory(int delta);
    Q_INVOKABLE void reload();
    Q_INVOKABLE void popToRoot();

    // Runtime view fault isolation (FYRE-VIEW-001), <FontFace>, geometry & a11y hooks
    Q_INVOKABLE void reportViewLoadError(const QString& nodeId, const QString& tagName, const QString& errorMessage);
    Q_INVOKABLE void loadFontFaceNode(
        const QString& nodeId,
        const QString& family,
        const QString& src,
        const QString& weight = QStringLiteral("400"),
        const QString& style = QStringLiteral("normal"),
        const QString& display = QStringLiteral("swap"));
    Q_INVOKABLE void reportNodeGeometry(
        const QString& nodeId,
        double x,
        double y,
        double width,
        double height,
        bool visible = true,
        double zIndex = 0.0,
        const QString& renderedText = {});
    Q_INVOKABLE void removeNodeGeometry(const QString& nodeId);
    Q_INVOKABLE QVariantMap nodeGeometry(const QString& nodeId) const;
    Q_INVOKABLE void reportScrollMetrics(
        const QString& nodeId,
        double contentWidth,
        double contentHeight,
        double offsetX,
        double offsetY,
        double viewportWidth,
        double viewportHeight);
    Q_INVOKABLE void updateViewportMetrics(
        double width,
        double height,
        double devicePixelRatio = 1.0,
        double refreshHz = 60.0);
    Q_INVOKABLE void notifyAccessibilityAnnouncement(const QString& nodeId, const QString& message);

    // Convenient C++ uint64_t NodeId overloads (not exposed to QML JS Number coercion)
    [[nodiscard]] QVariantMap nodeVariant(fyre::bridge::NodeId nodeId) const;
    [[nodiscard]] QStringList childIds(fyre::bridge::NodeId nodeId) const;
    void activate(fyre::bridge::NodeId nodeId);
    void editControl(fyre::bridge::NodeId nodeId, const QString& kind, const QVariant& value);
    void dispatchCustomEvent(fyre::bridge::NodeId nodeId, const QString& name, const QVariantMap& payload = {});
    bool dispatchCustomEventJson(fyre::bridge::NodeId nodeId, const QString& name, const QString& detailJson);
    void dispatchKeyEvent(fyre::bridge::NodeId nodeId, const QString& key, const QString& code, bool isDown, quint32 modifiers = 0);
    void dispatchImeEvent(fyre::bridge::NodeId nodeId, const QString& phase, const QString& text);
    void setFocus(fyre::bridge::NodeId nodeId, bool focused);
    void setHover(fyre::bridge::NodeId nodeId, bool hovered);
    void reportViewLoadError(fyre::bridge::NodeId nodeId, const QString& tagName, const QString& errorMessage);
    void loadFontFaceNode(
        fyre::bridge::NodeId nodeId,
        const QString& family,
        const QString& src,
        const QString& weight = QStringLiteral("400"),
        const QString& style = QStringLiteral("normal"),
        const QString& display = QStringLiteral("swap"));
    void reportNodeGeometry(
        fyre::bridge::NodeId nodeId,
        double x,
        double y,
        double width,
        double height,
        bool visible = true,
        double zIndex = 0.0,
        const QString& renderedText = {});
    void removeNodeGeometry(fyre::bridge::NodeId nodeId);
    [[nodiscard]] QVariantMap nodeGeometry(fyre::bridge::NodeId nodeId) const;
    void reportScrollMetrics(
        fyre::bridge::NodeId nodeId,
        double contentWidth,
        double contentHeight,
        double offsetX,
        double offsetY,
        double viewportWidth,
        double viewportHeight);
    void notifyAccessibilityAnnouncement(fyre::bridge::NodeId nodeId, const QString& message);

signals:
    void stateChanged();
    void navigationStateChanged();
    void connectionStateChanged();
    void activeDialogChanged();
    void lifecycleChanged();
    void lifecycleActionTriggered(const QString& action);
    void focusChanged();
    void scrollCommandChanged();
    void environmentChanged();
    void geometryUpdated();
    void accessibilityAnnouncement(const QString& nodeId, const QString& message);

private:
    void scheduleLayoutNotification();
    void rebuildPendingDialogsVariant();
    void showLifecycleOverlay(
        fyre::bridge::LifecycleKind kind,
        const QString& originUrl,
        const QString& errorMessage,
        int statusCode,
        const QString& failedUrl);
    void clearNodeProxies();
    [[nodiscard]] std::optional<fyre::bridge::TabHistory> queryHostTabHistory() const;

    fyre::bridge::FyreEngineHost* m_host = nullptr;
    fyre::bridge::TabId m_tabId = fyre::bridge::kInvalidTabId;
    QPointer<FyreFontRegistry> m_fontRegistry;
    fyre::bridge::LifecycleTemplateStore* m_lifecycleStore = nullptr;
    QPointer<FyreImageLoader> m_imageLoader;
    QPointer<FyreEnvironmentMonitor> m_envMonitor;
    FyreStore m_store;
    std::shared_ptr<fyre::bridge::GeometrySnapshot> m_geometry;
    fyre::bridge::ViewportMetrics m_lastViewport;
    bool m_isActiveTab = true;
    QTimer* m_layoutNotifyTimer = nullptr;
    FyreNavigationCoordinator* m_navigation = nullptr;
    LifecycleContext m_lifecycleContext;

    QHash<fyre::bridge::NodeId, FyreNodeProxy*> m_nodeProxies;
    std::deque<fyre::bridge::DialogRequest> m_pendingDialogQueue;

    QString m_currentUrl;
    QString m_pageTitle;
    fyre::bridge::ConnectionState m_connectionState = fyre::bridge::ConnectionState::connected();

    quint64 m_rootGeneration = 0;
    quint64 m_dataVersion = 0;
    quint64 m_lastScrollSeq = 0;
    bool m_inResync = false;
    bool m_reducedMotion = false;
    bool m_networkOffline = false;
    double m_lastCommitMs = 0.0;
    QVariantMap m_lastCommittedSnapshot;
    QVariantMap m_activeDialog;
    QVariantList m_pendingDialogs;
    QVariantMap m_lifecycleTemplateVariant;
    QVariantMap m_latestScrollCommand;
    std::function<void(const QString&)> m_lifecycleActionHandler;
};

class FyreEngine : public QObject {
    Q_OBJECT

    Q_PROPERTY(FyreTabSession* activeSession READ activeSession NOTIFY activeSessionChanged)
    Q_PROPERTY(int tabCount READ tabCount NOTIFY tabsChanged)
    Q_PROPERTY(QString themeId READ themeId NOTIFY themeChanged)
    Q_PROPERTY(QVariantMap theme READ theme NOTIFY themeChanged)
    Q_PROPERTY(QVariantList availableThemes READ availableThemes CONSTANT)
    Q_PROPERTY(QString acceptHeader READ acceptHeader NOTIFY profileChanged)
    Q_PROPERTY(bool autoReloadOnReconnect READ autoReloadOnReconnect WRITE setAutoReloadOnReconnect NOTIFY autoReloadOnReconnectChanged)
    Q_PROPERTY(FyreNetworkMonitor* networkMonitor READ networkMonitor CONSTANT)
    Q_PROPERTY(bool debugDxEnabled READ debugDxEnabled CONSTANT)
#ifdef FYRE_ENABLE_DEBUG_TOOLS
    Q_PROPERTY(bool diagnosticsHudVisible READ diagnosticsHudVisible WRITE setDiagnosticsHudVisible NOTIFY diagnosticsOverlayChanged)
    Q_PROPERTY(QString highlightedNodeId READ highlightedNodeId NOTIFY diagnosticsOverlayChanged)
#endif

public:
    explicit FyreEngine(
        fyre::bridge::FyreEngineHost* externalHost = nullptr,
        FyreElementRegistry* elementRegistry = nullptr,
        QObject* parent = nullptr);
    ~FyreEngine() override;

    // Lifecycle
    bool start();
    void shutdown();
    [[nodiscard]] bool isStarted() const { return m_started; }
    [[nodiscard]] bool isShutdown() const { return m_shutdown; }

    // Host & subsystems
    [[nodiscard]] fyre::bridge::FyreEngineHost* host() const { return m_host; }
    [[nodiscard]] fyre::bridge::CraneMockHost* craneMockHost() const;
    [[nodiscard]] fyre::bridge::LocalVmlMockHost* localMockHost() const;
    [[nodiscard]] std::shared_ptr<fyre::bridge::HostEventQueue> eventQueue() const { return m_eventQueue; }
    [[nodiscard]] fyre::bridge::LifecycleTemplateStore& lifecycleStore() { return m_lifecycleStore; }
    [[nodiscard]] const fyre::bridge::LifecycleTemplateStore& lifecycleStore() const { return m_lifecycleStore; }
    size_t ingestLifecycleVml(const QString& originUrl, const QString& rawVml);

    [[nodiscard]] FyreElementRegistry& elementRegistry() { return *m_elementRegistry; }
    [[nodiscard]] const FyreElementRegistry& elementRegistry() const { return *m_elementRegistry; }
    [[nodiscard]] FyreFontRegistry& fontRegistry() { return m_fontRegistry; }
    [[nodiscard]] const FyreFontRegistry& fontRegistry() const { return m_fontRegistry; }
    [[nodiscard]] FyreImageLoader& imageLoader() { return *m_imageLoader; }
    [[nodiscard]] const FyreImageLoader& imageLoader() const { return *m_imageLoader; }
    [[nodiscard]] FyreCapabilityRegistry& capabilities() { return m_capabilities; }
    [[nodiscard]] const FyreCapabilityRegistry& capabilities() const { return m_capabilities; }
    [[nodiscard]] FyreNetworkMonitor* networkMonitor() const { return m_networkMonitor; }
    [[nodiscard]] FyreEnvironmentMonitor* environmentMonitor() const { return m_environmentMonitor; }
    [[nodiscard]] FyreWindowCoordinator* windowCoordinator() const { return m_windowCoordinator; }
    [[nodiscard]] FyreDeepLinkRouter* deepLinkRouter() const { return m_deepLinkRouter; }

    // Thread-safe event queue drainer (runs automatically on Qt GUI thread)
    Q_INVOKABLE void drainHostEvents();

    // Multi-tab API (lossless decimal string IDs for QML + uint64_t C++ overloads)
    [[nodiscard]] FyreTabSession* activeSession() const { return m_activeSession.data(); }
    [[nodiscard]] int tabCount() const { return static_cast<int>(m_sessions.size()); }
    [[nodiscard]] QVector<fyre::bridge::TabId> openTabIds() const;
    Q_INVOKABLE FyreTabSession* openTab(const QString& initialUrl = {});
    Q_INVOKABLE FyreTabSession* createSession(const QString& initialPath = {});
    Q_INVOKABLE bool closeTab(const QString& tabId);
    Q_INVOKABLE FyreTabSession* session(const QString& tabId) const;
    Q_INVOKABLE bool setActiveTab(const QString& tabId);
    bool closeTab(fyre::bridge::TabId tabId);
    [[nodiscard]] FyreTabSession* session(fyre::bridge::TabId tabId) const;
    bool setActiveTab(fyre::bridge::TabId tabId);

    // Theme & profile
    [[nodiscard]] QString themeId() const { return toWireString(m_theme); }
    [[nodiscard]] QVariantMap theme() const { return paletteForTheme(m_theme).toVariantMap(); }
    [[nodiscard]] QVariantList availableThemes() const { return allOmarchyPalettesVariant(); }
    [[nodiscard]] const QtClientProfile& clientProfile() const { return m_profile; }
    [[nodiscard]] QString acceptHeader() const { return m_profile.toAcceptHeader(); }
    [[nodiscard]] bool hasExplicitThemeOverride() const { return m_hasExplicitThemeOverride; }
    Q_INVOKABLE void setTheme(const QString& themeId);
    void setClientProfile(const QtClientProfile& profile);

    // Capabilities
    bool registerCapability(std::shared_ptr<FyreCapabilityProvider> provider);
    bool unregisterCapability(const QString& capabilityId);
    Q_INVOKABLE QStringList registeredCapabilityIds() const;

    // Dialect manifest & DevTools
    bool syncDialectManifest();
    [[nodiscard]] fyre::bridge::DialectManifest currentDialectManifest() const;
    Q_INVOKABLE QString currentDialectManifestJson() const;

    std::optional<fyre::bridge::DevToolsInfo> startDevTools(const fyre::bridge::DevToolsOptions& options);
    void stopDevTools();
    [[nodiscard]] std::optional<fyre::bridge::DevToolsInfo> devToolsInfo() const;

    // Memory pressure, storage flush, auto-reload & session persistence
    [[nodiscard]] bool autoReloadOnReconnect() const { return m_autoReloadOnReconnect; }
    void setAutoReloadOnReconnect(bool enabled);
    void handleMemoryPressure(MemoryPressureLevel level);
    Q_INVOKABLE void triggerMemoryPressure(const QString& level);
    Q_INVOKABLE void flushStorage();

    [[nodiscard]] FyreRestorableSessionState captureSessionState() const;
    bool restoreSessionState(const FyreRestorableSessionState& state);
    [[nodiscard]] std::optional<QByteArray> serializeSessionState() const;
    bool restoreSessionStateJson(const QByteArray& json);

    // Debug-only DX support (stripped completely in Release builds — single & multi-config!)
    [[nodiscard]] bool debugDxEnabled() const {
#ifdef FYRE_ENABLE_DEBUG_TOOLS
        return true;
#else
        return false;
#endif
    }
#ifdef FYRE_ENABLE_DEBUG_TOOLS
    [[nodiscard]] bool diagnosticsHudVisible() const { return m_diagnosticsHudVisible; }
    void setDiagnosticsHudVisible(bool visible);
    [[nodiscard]] QString highlightedNodeId() const { return nodeIdToString(m_highlightedNodeId); }
    [[nodiscard]] fyre::bridge::NodeId rawHighlightedNodeId() const { return m_highlightedNodeId; }
    Q_INVOKABLE void setHighlightedNode(const QString& nodeId);
    void setHighlightedNode(fyre::bridge::NodeId nodeId);
    Q_INVOKABLE void clearHighlightedNode();
    Q_INVOKABLE QVariantMap diagnosticsOverlaySnapshot() const;
#endif

    static void registerQmlImageProvider(QQmlEngine* qmlEngine, FyreImageLoader* imageLoader = nullptr);

signals:
    void activeSessionChanged();
    void tabsChanged();
    void themeChanged();
    void profileChanged();
    void autoReloadOnReconnectChanged();
    void memoryPressureHandled(int level);
#ifdef FYRE_ENABLE_DEBUG_TOOLS
    void diagnosticsOverlayChanged();
#endif

private:
    class BridgeEventDelegate;

    void registerDefaultCapabilities();
    void wireHostHooks();
    void enqueueHostEvent(fyre::bridge::HostEvent event);
    void dispatchHostEventOnUiThread(const fyre::bridge::HostEvent& event);

    std::unique_ptr<fyre::bridge::LocalVmlMockHost> m_ownedHost;
    fyre::bridge::FyreEngineHost* m_host = nullptr;
    std::shared_ptr<fyre::bridge::HostEventQueue> m_eventQueue;
    std::unique_ptr<BridgeEventDelegate> m_bridgeDelegate;
    bool m_drainingQueue = false;

    fyre::bridge::LifecycleTemplateStore m_lifecycleStore;
    FyreElementRegistry* m_elementRegistry = nullptr;
    quint64 m_registryListenerToken = 0;

    FyreFontRegistry m_fontRegistry;
    QPointer<FyreImageLoader> m_imageLoader;
    FyreCapabilityRegistry m_capabilities;
    FyreNetworkMonitor* m_networkMonitor = nullptr;
    FyreEnvironmentMonitor* m_environmentMonitor = nullptr;
    FyreWindowCoordinator* m_windowCoordinator = nullptr;
    FyreDeepLinkRouter* m_deepLinkRouter = nullptr;

    QHash<fyre::bridge::TabId, FyreTabSession*> m_sessions;
    QPointer<FyreTabSession> m_activeSession;
    QtClientProfile m_profile;
    OmarchyTheme m_theme = OmarchyTheme::TokyoNight;
    bool m_hasExplicitThemeOverride = false;
    bool m_started = false;
    bool m_shutdown = false;
    bool m_autoReloadOnReconnect = true;

#ifdef FYRE_ENABLE_DEBUG_TOOLS
    bool m_diagnosticsHudVisible = false;
    fyre::bridge::NodeId m_highlightedNodeId = fyre::bridge::kInvalidNodeId;
#endif
};

} // namespace fyre::qt
