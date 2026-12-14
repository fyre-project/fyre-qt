#pragma once

#include "fyre/bridge/engine_host.h"
#include "fyre/bridge/geometry.h"
#include "fyre/bridge/mock_host.h"
#include "fyre/bridge/profile.h"
#include "fyre/bridge/types.h"
#include "fyre/qt/fyre_capabilities.h"
#include "fyre/qt/fyre_element_registry.h"
#include "fyre/qt/fyre_environment.h"
#include "fyre/qt/fyre_font_registry.h"
#include "fyre/qt/fyre_image_loader.h"
#include "fyre/qt/fyre_navigation.h"
#include "fyre/qt/fyre_network_monitor.h"
#include "fyre/qt/fyre_store.h"
#include "fyre/qt/fyre_theme.h"
#include "fyre/qt/fyre_window_coordinator.h"

#include <QHash>
#include <QObject>
#include <QPointer>
#include <QQmlEngine>
#include <QString>
#include <QVariant>
#include <QVariantList>
#include <QVariantMap>

#include <functional>
#include <memory>
#include <optional>

class QTimer;

namespace fyre::qt {

void initFyreQtResources();

class FyreTabSession : public QObject {
    Q_OBJECT

    Q_PROPERTY(qulonglong tabId READ tabId CONSTANT)
    Q_PROPERTY(qulonglong rootNodeId READ rootNodeId NOTIFY stateChanged)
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
    Q_PROPERTY(qulonglong focusedNodeId READ focusedNodeId NOTIFY focusChanged)
    Q_PROPERTY(QVariantMap latestScrollCommand READ latestScrollCommand NOTIFY scrollCommandChanged)
    Q_PROPERTY(bool reducedMotion READ reducedMotion NOTIFY environmentChanged)
    Q_PROPERTY(FyreImageLoader* imageLoader READ imageLoader CONSTANT)

public:
    explicit FyreTabSession(
        fyre::bridge::FyreEngineHost* host,
        fyre::bridge::TabId tabId,
        FyreFontRegistry* fontRegistry,
        FyreElementRegistry* elementRegistry = nullptr,
        FyreImageLoader* imageLoader = nullptr,
        QObject* parent = nullptr);
    ~FyreTabSession() override;

    [[nodiscard]] qulonglong tabId() const { return static_cast<qulonglong>(m_tabId); }
    [[nodiscard]] qulonglong rootNodeId() const;
    [[nodiscard]] quint64 rootGeneration() const { return m_rootGeneration; }
    [[nodiscard]] quint64 dataVersion() const { return m_dataVersion; }
    [[nodiscard]] QVariantMap rootNodeVariant() const;
    [[nodiscard]] int nodeCount() const { return m_store.nodeCount(); }
    [[nodiscard]] int diagnosticCount() const { return static_cast<int>(m_store.diagnostics().size()); }
    [[nodiscard]] QVariantList diagnosticsVariant() const;
    [[nodiscard]] quint64 revision() const { return m_store.revision(); }
    [[nodiscard]] QString pageTitle() const { return m_store.title(); }
    [[nodiscard]] QString currentUrl() const;
    [[nodiscard]] int historyDepth() const;
    [[nodiscard]] bool canGoBack() const;
    [[nodiscard]] bool canGoForward() const;
    [[nodiscard]] QString connectionState() const;
    [[nodiscard]] bool isOffline() const;
    [[nodiscard]] QVariantMap activeDialog() const { return m_activeDialog; }
    [[nodiscard]] int pendingDialogCount() const { return static_cast<int>(m_pendingDialogs.size()); }
    [[nodiscard]] QVariantList pendingDialogs() const { return m_pendingDialogs; }
    [[nodiscard]] QVariantMap lifecycleTemplateVariant() const { return m_lifecycleTemplateVariant; }
    [[nodiscard]] double lastCommitMs() const { return m_lastCommitMs; }
    [[nodiscard]] FyreNavigationCoordinator* navigation() const { return m_navigation; }
    [[nodiscard]] qulonglong focusedNodeId() const;
    [[nodiscard]] QVariantMap latestScrollCommand() const { return m_latestScrollCommand; }
    [[nodiscard]] bool reducedMotion() const { return m_reducedMotion; }
    [[nodiscard]] FyreImageLoader* imageLoader() const { return m_imageLoader.data(); }

    [[nodiscard]] FyreStore& store() { return m_store; }
    [[nodiscard]] const FyreStore& store() const { return m_store; }
    [[nodiscard]] const fyre::bridge::GeometrySnapshot& geometry() const { return m_geometry; }
    [[nodiscard]] fyre::bridge::GeometrySnapshot& geometry() { return m_geometry; }
    [[nodiscard]] FyreFontRegistry* fontRegistry() const { return m_fontRegistry.data(); }
    [[nodiscard]] fyre::bridge::FyreEngineHost* host() const { return m_host.data(); }

    void setEnvironmentMonitor(FyreEnvironmentMonitor* envMonitor) { m_envMonitor = envMonitor; }
    void setActiveTabFlag(bool active);
    void setLifecycleActionHandler(std::function<void(const QString&)> handler);
    void setReducedMotion(bool reduced);
    void setNetworkOffline(bool offline);
    void applyCommit(const fyre::bridge::RenderCommit& commit);
    void refreshFromStore();
    void shrinkForMemoryPressure(bool aggressive = false);

    Q_INVOKABLE QVariantMap nodeVariant(qulonglong nodeId) const;
    Q_INVOKABLE QVariantList childIds(qulonglong nodeId) const;
    Q_INVOKABLE void activate(qulonglong nodeId);
    Q_INVOKABLE void editControl(qulonglong nodeId, const QString& kind, const QVariant& value);
    Q_INVOKABLE void updateBinding(
        qulonglong nodeId,
        const QString& attributeName,
        const QVariant& value,
        const QString& eventName = {});
    Q_INVOKABLE void dispatchCustomEvent(
        qulonglong nodeId,
        const QString& name,
        const QVariantMap& payload = {});
    Q_INVOKABLE bool dispatchCustomEventJson(
        qulonglong nodeId,
        const QString& name,
        const QString& detailJson);
    Q_INVOKABLE void dispatchKeyEvent(
        qulonglong nodeId,
        const QString& key,
        const QString& code,
        bool isDown,
        quint32 modifiers = 0);
    Q_INVOKABLE void dispatchImeEvent(
        qulonglong nodeId,
        const QString& phase,
        const QString& text);
    Q_INVOKABLE void setFocus(qulonglong nodeId, bool focused);
    Q_INVOKABLE void setHover(qulonglong nodeId, bool hovered);
    Q_INVOKABLE void respondDialog(bool accepted, const QString& text = {});
    Q_INVOKABLE void triggerLifecycleAction(const QString& action);
    Q_INVOKABLE void navigate(const QString& path);
    Q_INVOKABLE void goBack();
    Q_INVOKABLE void goForward();
    Q_INVOKABLE bool goHistory(int delta);
    Q_INVOKABLE void reload();
    Q_INVOKABLE void popToRoot();

    // Runtime view fault isolation (FYRE-VIEW-001), <FontFace>, geometry & a11y hooks
    Q_INVOKABLE void reportViewLoadError(qulonglong nodeId, const QString& tagName, const QString& errorMessage);
    Q_INVOKABLE void loadFontFaceNode(
        qulonglong nodeId,
        const QString& family,
        const QString& src,
        const QString& weight = QStringLiteral("400"),
        const QString& style = QStringLiteral("normal"),
        const QString& display = QStringLiteral("swap"));
    Q_INVOKABLE void reportNodeGeometry(
        qulonglong nodeId,
        double x,
        double y,
        double width,
        double height,
        bool visible = true,
        double zIndex = 0.0,
        const QString& renderedText = {});
    Q_INVOKABLE void removeNodeGeometry(qulonglong nodeId);
    Q_INVOKABLE QVariantMap nodeGeometry(qulonglong nodeId) const;
    Q_INVOKABLE void reportScrollMetrics(
        qulonglong nodeId,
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
    Q_INVOKABLE void notifyAccessibilityAnnouncement(qulonglong nodeId, const QString& message);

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
    void accessibilityAnnouncement(qulonglong nodeId, const QString& message);

private:
    void handleHostCommit(const fyre::bridge::RenderCommit& commit);
    void handleHostNavigation(const fyre::bridge::NavigationEvent& event);
    void handleHostDialogRequest(const fyre::bridge::DialogRequest& request);
    void handleHostDialogResponse(const fyre::bridge::DialogResponse& response);
    void handleHostConnectionState(fyre::bridge::ConnectionState state);
    void scheduleLayoutNotification();
    void updateActiveDialogFromHost();
    void updateLifecycleOverlay(const fyre::bridge::NavigationEvent& event);

    QPointer<fyre::bridge::FyreEngineHost> m_host;
    fyre::bridge::TabId m_tabId = fyre::bridge::kInvalidTabId;
    QPointer<FyreFontRegistry> m_fontRegistry;
    QPointer<FyreImageLoader> m_imageLoader;
    QPointer<FyreEnvironmentMonitor> m_envMonitor;
    FyreStore m_store;
    fyre::bridge::GeometrySnapshot m_geometry;
    fyre::bridge::ViewportMetrics m_lastViewport;
    bool m_isActiveTab = true;
    QTimer* m_layoutNotifyTimer = nullptr;
    FyreNavigationCoordinator* m_navigation = nullptr;
    LifecycleContext m_lifecycleContext;

    quint64 m_rootGeneration = 0;
    quint64 m_dataVersion = 0;
    quint64 m_lastCommitRevision = 0;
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

    quint64 m_commitListenerToken = 0;
    quint64 m_navListenerToken = 0;
    quint64 m_dialogReqListenerToken = 0;
    quint64 m_dialogRespListenerToken = 0;
    quint64 m_connListenerToken = 0;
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
#ifndef NDEBUG
    Q_PROPERTY(bool diagnosticsHudVisible READ diagnosticsHudVisible WRITE setDiagnosticsHudVisible NOTIFY diagnosticsOverlayChanged)
    Q_PROPERTY(qulonglong highlightedNodeId READ highlightedNodeId NOTIFY diagnosticsOverlayChanged)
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
    [[nodiscard]] fyre::bridge::LocalVmlMockHost* localMockHost() const;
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

    // Multi-tab API
    [[nodiscard]] FyreTabSession* activeSession() const { return m_activeSession.data(); }
    [[nodiscard]] int tabCount() const { return static_cast<int>(m_sessions.size()); }
    [[nodiscard]] QVector<fyre::bridge::TabId> openTabIds() const;
    Q_INVOKABLE FyreTabSession* openTab(const QString& initialUrl = {});
    Q_INVOKABLE FyreTabSession* createSession(const QString& initialPath = {});
    Q_INVOKABLE bool closeTab(qulonglong tabId);
    Q_INVOKABLE FyreTabSession* session(qulonglong tabId) const;
    Q_INVOKABLE bool setActiveTab(qulonglong tabId);

    // Theme & profile
    [[nodiscard]] QString themeId() const { return fyre::bridge::toWireString(m_theme); }
    [[nodiscard]] QVariantMap theme() const { return paletteForTheme(m_theme).toVariantMap(); }
    [[nodiscard]] QVariantList availableThemes() const { return allOmarchyPalettesVariant(); }
    [[nodiscard]] QString acceptHeader() const;
    [[nodiscard]] bool hasExplicitThemeOverride() const { return m_hasExplicitThemeOverride; }
    Q_INVOKABLE void setTheme(const QString& themeId);
    void setClientProfile(const fyre::bridge::ClientProfile& profile);

    // Capabilities
    void registerCapability(std::shared_ptr<FyreCapabilityProvider> provider);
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
    void handleMemoryPressure(fyre::bridge::MemoryPressureLevel level);
    Q_INVOKABLE void triggerMemoryPressure(const QString& level);
    Q_INVOKABLE void flushStorage();

    [[nodiscard]] FyreRestorableSessionState captureSessionState() const;
    bool restoreSessionState(const FyreRestorableSessionState& state);
    [[nodiscard]] std::optional<QByteArray> serializeSessionState() const;
    bool restoreSessionStateJson(const QByteArray& json);

    // Debug-only DX support (stripped completely in Release builds)
    [[nodiscard]] bool debugDxEnabled() const {
#ifndef NDEBUG
        return true;
#else
        return false;
#endif
    }
#ifndef NDEBUG
    [[nodiscard]] bool diagnosticsHudVisible() const { return m_diagnosticsHudVisible; }
    void setDiagnosticsHudVisible(bool visible);
    [[nodiscard]] qulonglong highlightedNodeId() const { return m_highlightedNodeId; }
    Q_INVOKABLE void setHighlightedNode(qulonglong nodeId);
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
#ifndef NDEBUG
    void diagnosticsOverlayChanged();
#endif

private:
    void registerDefaultCapabilities();
    void wireHostHooks();

    std::unique_ptr<fyre::bridge::LocalVmlMockHost> m_ownedHost;
    QPointer<fyre::bridge::FyreEngineHost> m_host;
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
    fyre::bridge::OmarchyTheme m_theme = fyre::bridge::OmarchyTheme::TokyoNight;
    bool m_hasExplicitThemeOverride = false;
    bool m_started = false;
    bool m_shutdown = false;
    bool m_autoReloadOnReconnect = true;

#ifndef NDEBUG
    bool m_diagnosticsHudVisible = false;
    qulonglong m_highlightedNodeId = 0;
#endif
};

} // namespace fyre::qt
