#pragma once

#include "fyre/bridge/geometry.h"
#include "fyre/bridge/profile.h"
#include "fyre/bridge/types.h"
#include "fyre/bridge/vss.h"

#include <QObject>
#include <QString>
#include <QStringList>
#include <QVector>

#include <functional>
#include <optional>

namespace fyre::bridge {

class FyreEngineHost : public QObject {
    Q_OBJECT

public:
    using CommitListener = std::function<void(const RenderCommit&)>;
    using NavigationListener = std::function<void(const NavigationEvent&)>;
    using DialogListener = std::function<void(const DialogRequest&)>;
    using DialogResponseHandler = std::function<void(const DialogResponse&)>;
    using InputEventHandler = std::function<void(const InputEvent&)>;
    using ConnectionStateListener = std::function<void(ConnectionState)>;
    using CapabilityInvokeHandler = std::function<QString(
        const QString& capabilityId,
        const QString& method,
        const QString& payloadJson)>;
    using NativeFunctionHandler = std::function<QString(
        TabId tabId,
        NodeId nodeId,
        const QString& functionName,
        const QString& argumentJson)>;

    explicit FyreEngineHost(QObject* parent = nullptr) : QObject(parent) {}
    ~FyreEngineHost() override = default;

    // Lifecycle
    virtual bool start() = 0;
    virtual void shutdown() = 0;
    [[nodiscard]] virtual bool isStarted() const = 0;
    [[nodiscard]] virtual bool isShutdown() const = 0;

    // Tabs & navigation
    virtual TabId createTab(const QString& initialPath = {}) = 0;
    virtual void closeTab(TabId tabId) = 0;
    [[nodiscard]] virtual bool hasTab(TabId tabId) const = 0;
    [[nodiscard]] virtual QVector<TabId> openTabIds() const = 0;

    virtual bool navigate(TabId tabId, const QString& path) = 0;
    virtual bool goBack(TabId tabId) = 0;
    virtual bool goForward(TabId tabId) = 0;
    virtual bool goHistory(TabId tabId, qint64 delta) = 0;
    virtual bool reload(TabId tabId) = 0;
    virtual bool popToRoot(TabId tabId) = 0;
    virtual bool requestResync(TabId tabId) = 0;

    [[nodiscard]] virtual bool canGoBack(TabId tabId) const = 0;
    [[nodiscard]] virtual bool canGoForward(TabId tabId) const = 0;
    [[nodiscard]] virtual QString currentPath(TabId tabId) const = 0;
    [[nodiscard]] virtual QStringList historyEntries(TabId tabId) const = 0;
    [[nodiscard]] virtual int historyIndex(TabId tabId) const = 0;

    // Snapshots & ops
    [[nodiscard]] virtual std::optional<SubtreeNode> nodeSnapshot(TabId tabId) const = 0;
    [[nodiscard]] virtual std::optional<RenderCommit> lastCommit(TabId tabId) const = 0;
    [[nodiscard]] virtual std::optional<LifecycleTemplate> lastLifecycleTemplate(TabId tabId) const = 0;
    virtual std::optional<RenderCommit> emitOps(TabId tabId, const QVector<RenderOp>& ops) = 0;

    virtual std::optional<RenderCommit> setFocusedNode(TabId tabId, std::optional<NodeId> nodeId) = 0;
    virtual std::optional<RenderCommit> setHoveredNode(TabId tabId, NodeId nodeId, bool hovered) = 0;
    virtual std::optional<RenderCommit> setActiveNode(TabId tabId, NodeId nodeId, bool active) = 0;

    // Input & dialogs
    virtual void setInputHandler(InputEventHandler handler) = 0;
    virtual void dispatchInputEvent(const InputEvent& event) = 0;
    virtual bool respondDialog(const DialogResponse& response) = 0;
    [[nodiscard]] virtual QVector<DialogRequest> pendingDialogs(TabId tabId = kInvalidTabId) const = 0;

    // Profile, environment, reachability & maintenance
    [[nodiscard]] virtual ClientProfile clientProfile() const = 0;
    virtual void setClientProfile(const ClientProfile& profile) = 0;
    virtual QVector<RenderCommit> syncClientProfile(const ClientProfile& newProfile) = 0;

    virtual void setViewport(TabId tabId, const ViewportMetrics& metrics) = 0;
    virtual void setCssEnv(TabId tabId, const CssEnv& env) = 0;
    virtual void setPreferences(const UserPreferences& prefs) = 0;
    virtual void setVisibility(TabId tabId, bool visible) = 0;
    virtual void setNetworkReachability(const ReachabilityState& state) = 0;
    virtual void notifyLayoutUpdated(TabId tabId) = 0;
    virtual void notifyMemoryPressure(MemoryPressureLevel level) = 0;
    virtual void flushStorage() = 0;

    // Dialect manifest, capabilities, native functions & DevTools (crane-mock v0.2.0)
    virtual bool registerDialectManifest(const DialectManifest& manifest) = 0;
    [[nodiscard]] virtual std::optional<DialectManifest> queryDialectManifest() const = 0;
    [[nodiscard]] virtual QString dialectManifestToJson(const DialectManifest& manifest) const = 0;

    virtual void registerCapabilityId(const QString& capabilityId) = 0;
    virtual void unregisterCapabilityId(const QString& capabilityId) = 0;
    [[nodiscard]] virtual QStringList registeredCapabilityIds() const = 0;
    virtual void setCapabilityHook(CapabilityInvokeHandler handler) = 0;
    virtual std::optional<QString> invokeCapability(
        const QString& capabilityId,
        const QString& method,
        const QString& payloadJson) = 0;

    virtual void setNativeFunctionHook(NativeFunctionHandler handler) = 0;
    virtual std::optional<QString> invokeNativeFunction(
        TabId tabId,
        NodeId nodeId,
        const QString& functionName,
        const QString& argumentJson) = 0;

    virtual std::optional<DevToolsInfo> startDevTools(const DevToolsOptions& options) = 0;
    virtual void stopDevTools() = 0;
    [[nodiscard]] virtual std::optional<DevToolsInfo> queryDevToolsInfo() const = 0;

    // Geometry, lifecycle store, capabilities & connection state
    [[nodiscard]] virtual ConnectionState connectionState() const = 0;
    [[nodiscard]] virtual GeometrySnapshot& geometry() = 0;
    [[nodiscard]] virtual const GeometrySnapshot& geometry() const = 0;
    [[nodiscard]] virtual LifecycleTemplateStore& lifecycleTemplates() = 0;
    [[nodiscard]] virtual const LifecycleTemplateStore& lifecycleTemplates() const = 0;
    [[nodiscard]] virtual DialectCapabilities& capabilities() = 0;
    [[nodiscard]] virtual const DialectCapabilities& capabilities() const = 0;
    virtual void syncDialectCapabilities() = 0;

    // Listeners
    virtual quint64 addCommitListener(CommitListener listener) = 0;
    virtual void removeCommitListener(quint64 token) = 0;
    virtual quint64 addNavigationListener(NavigationListener listener) = 0;
    virtual void removeNavigationListener(quint64 token) = 0;
    virtual quint64 addDialogListener(DialogListener listener) = 0;
    virtual void removeDialogListener(quint64 token) = 0;
    virtual quint64 addDialogResponseListener(DialogResponseHandler listener) = 0;
    virtual void removeDialogResponseListener(quint64 token) = 0;
    virtual quint64 addConnectionStateListener(ConnectionStateListener listener) = 0;
    virtual void removeConnectionStateListener(quint64 token) = 0;

signals:
    void commitReady(const fyre::bridge::RenderCommit& commit);
    void navigationEvent(const fyre::bridge::NavigationEvent& event);
    void dialogRequested(const fyre::bridge::DialogRequest& request);
    void dialogResponded(const fyre::bridge::DialogResponse& response);
    void connectionStateChanged(fyre::bridge::ConnectionState state);
    void consoleMessage(quint8 level, const QString& message);
    void fontFaceReceived(const fyre::bridge::FontFaceDescriptor& fontFace);
};

} // namespace fyre::bridge
