#include "fyre/qt/fyre_engine.h"

#include "fyre/qt/fyre_diagnostics.h"
#include "fyre/qt/fyre_image_provider.h"
#include "fyre/qt/fyre_style_parser.h"

#include <fyre/bridge/url_sanitizer.hpp>

#include <QAccessible>
#include <QDesktopServices>
#include <QDir>
#include <QElapsedTimer>
#include <QJSEngine>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QMetaObject>
#include <QStandardPaths>
#include <QThread>
#include <QTimer>
#include <QUrl>

#include <algorithm>
#include <cmath>
#include <filesystem>

#ifdef FYRE_ENABLE_DEBUG_TOOLS
namespace fyre::qt::detail {
void initDebugQmlResources();
} // namespace fyre::qt::detail
#endif

static void initFyreQtQmlResourceImpl() {
    Q_INIT_RESOURCE(fyre_qt_qml);
#ifdef FYRE_ENABLE_DEBUG_TOOLS
    fyre::qt::detail::initDebugQmlResources();
#endif
}

namespace fyre::qt {

using fyre::bridge::ClientProfile;
using fyre::bridge::ColorScheme;
using fyre::bridge::ConnectionState;
using fyre::bridge::ConnectionStateTag;
using fyre::bridge::ConsoleLevel;
using fyre::bridge::ConsoleMessage;
using fyre::bridge::ControlState;
using fyre::bridge::CraneMockHost;
using fyre::bridge::DevToolsInfo;
using fyre::bridge::DevToolsOptions;
using fyre::bridge::DialectManifest;
using fyre::bridge::DialogKind;
using fyre::bridge::DialogRequest;
using fyre::bridge::DialogResponse;
using fyre::bridge::FontFacePayload;
using fyre::bridge::FyreEngineHost;
using fyre::bridge::FyreEngineHostDelegate;
using fyre::bridge::GeometrySnapshot;
using fyre::bridge::HostEvent;
using fyre::bridge::HostEventKind;
using fyre::bridge::HostEventQueue;
using fyre::bridge::ImePhase;
using fyre::bridge::InputEvent;
using fyre::bridge::kInvalidNodeId;
using fyre::bridge::kInvalidTabId;
using fyre::bridge::LifecycleKind;
using fyre::bridge::LifecyclePresentation;
using fyre::bridge::LifecycleTemplateStore;
using fyre::bridge::LifecycleTier;
using fyre::bridge::LocalVmlMockHost;
using fyre::bridge::NavigationEvent;
using fyre::bridge::NavigationFailure;
using fyre::bridge::NodeId;
using fyre::bridge::ReachabilityState;
using fyre::bridge::Rect;
using fyre::bridge::RenderCommit;
using fyre::bridge::ScrollMetrics;
using fyre::bridge::Status;
using fyre::bridge::TabHistory;
using fyre::bridge::TabId;
using fyre::bridge::UrlContext;
using fyre::bridge::ViewportMetrics;

namespace {

constexpr int kMaxHistoryDelta = 1024;

QString connectionStateToWireString(const ConnectionState& st) {
    switch (st.tag) {
    case ConnectionStateTag::Launch: return QStringLiteral("launch");
    case ConnectionStateTag::Connecting: return QStringLiteral("connecting");
    case ConnectionStateTag::Connected: return QStringLiteral("connected");
    case ConnectionStateTag::Disconnected: return QStringLiteral("disconnected");
    case ConnectionStateTag::Error: return QStringLiteral("error");
    }
    return QStringLiteral("disconnected");
}

QString dialogKindToWireString(DialogKind kind) {
    switch (kind) {
    case DialogKind::Alert: return QStringLiteral("alert");
    case DialogKind::Confirm: return QStringLiteral("confirm");
    case DialogKind::Prompt: return QStringLiteral("prompt");
    }
    return QStringLiteral("alert");
}

QString lifecycleKindToWireString(LifecycleKind kind) {
    switch (kind) {
    case LifecycleKind::Launch: return QStringLiteral("launch");
    case LifecycleKind::Connecting: return QStringLiteral("connecting");
    case LifecycleKind::Disconnected: return QStringLiteral("disconnected");
    case LifecycleKind::Error: return QStringLiteral("error");
    }
    return QStringLiteral("error");
}

QString lifecycleTierToWireString(LifecycleTier tier) {
    switch (tier) {
    case LifecycleTier::LiveRemoteHead: return QStringLiteral("remote");
    case LifecycleTier::PersistedRemoteHead: return QStringLiteral("cached");
    case LifecycleTier::Bundled: return QStringLiteral("bundled");
    case LifecycleTier::BuiltIn: return QStringLiteral("default");
    }
    return QStringLiteral("default");
}

QString lifecyclePresentationToWireString(LifecyclePresentation pres, LifecycleKind kind) {
    if (pres == LifecyclePresentation::Automatic) {
        return (kind == LifecycleKind::Disconnected)
            ? QStringLiteral("overlay")
            : QStringLiteral("replace");
    }
    return pres == LifecyclePresentation::Overlay ? QStringLiteral("overlay") : QStringLiteral("replace");
}

TargetPlatform detectTargetPlatform() {
#if defined(Q_OS_MACOS)
    return TargetPlatform::MacOS;
#elif defined(Q_OS_WIN)
    return TargetPlatform::Windows;
#elif defined(Q_OS_LINUX)
    if (!qEnvironmentVariableIsEmpty("WAYLAND_DISPLAY")) {
        return TargetPlatform::LinuxWayland;
    }
    return TargetPlatform::LinuxX11;
#else
    return TargetPlatform::Unknown;
#endif
}

QString detectDesktopEnvironment() {
    const QString desktop = qEnvironmentVariable("XDG_CURRENT_DESKTOP").trimmed();
    if (!desktop.isEmpty()) {
        return desktop.toLower();
    }
#if defined(Q_OS_MACOS)
    return QStringLiteral("macos");
#elif defined(Q_OS_WIN)
    return QStringLiteral("windows");
#else
    return QStringLiteral("generic");
#endif
}

QtClientProfile defaultQtProfile() {
    QtClientProfile p;
    p.dialect = QStringLiteral("qt");
    p.mediaType = QStringLiteral("text/qt+vml");
    p.specVersion = QStringLiteral("1.2");
    p.vmlVersion = QStringLiteral("2.1");
    p.vssVersion = QStringLiteral("1.1");
    p.qtVersion = QString::fromLatin1(qVersion());
    p.platform = detectTargetPlatform();
    p.desktopEnvironment = detectDesktopEnvironment();
    p.omarchyTheme = OmarchyTheme::TokyoNight;
    p.colorScheme = QStringLiteral("dark");
    p.scaleFactor = 1.0;
    p.viewportWidth = 1280;
    p.viewportHeight = 800;
    return p;
}

std::filesystem::path defaultLifecycleCachePath() {
    QString base = QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
    if (base.isEmpty()) {
        base = QDir::tempPath();
    }
    return std::filesystem::path(toStdString(base)) / "fyre-qt" / "lifecycle-templates";
}

} // namespace

void initFyreQtResources() {
    static const bool initialized = []() {
        initFyreQtQmlResourceImpl();
        return true;
    }();
    Q_UNUSED(initialized);
}

// ============================================================================
// FyreEngine::BridgeEventDelegate — pushes ALL host callbacks into HostEventQueue
// ============================================================================

class FyreEngine::BridgeEventDelegate final : public FyreEngineHostDelegate {
public:
    explicit BridgeEventDelegate(FyreEngine* engine)
        : m_engine(engine) {}

    void onRenderCommit(const RenderCommit& commit) override {
        if (m_engine) {
            m_engine->enqueueHostEvent(HostEvent::renderCommit(commit.tabId, commit));
        }
    }

    void onNavigationEvent(const NavigationEvent& event) override {
        if (m_engine) {
            m_engine->enqueueHostEvent(HostEvent::navigation(event.tabId, event));
        }
    }

    void onDialogRequest(const DialogRequest& request) override {
        if (m_engine) {
            m_engine->enqueueHostEvent(HostEvent::dialogRequest(request.tabId, request));
        }
    }

    void onConsoleMessage(const ConsoleMessage& message) override {
        if (m_engine) {
            m_engine->enqueueHostEvent(HostEvent::consoleMessage(kInvalidTabId, message));
        }
    }

    void onNavigationFailure(const NavigationFailure& failure) override {
        if (m_engine) {
            m_engine->enqueueHostEvent(HostEvent::navigationFailure(failure.tabId, failure));
        }
    }

    void onConnectionStateChanged(TabId tabId, const ConnectionState& state) override {
        if (m_engine) {
            m_engine->enqueueHostEvent(HostEvent::connectionState(tabId, state));
        }
    }

    void onFontFace(TabId tabId, const FontFacePayload& fontFace) override {
        if (m_engine) {
            m_engine->enqueueHostEvent(HostEvent::fontFace(tabId, fontFace));
        }
    }

private:
    QPointer<FyreEngine> m_engine;
};

// ============================================================================
// FyreTabSession
// ============================================================================

FyreTabSession::FyreTabSession(
    FyreEngineHost* host,
    TabId tabId,
    FyreFontRegistry* fontRegistry,
    LifecycleTemplateStore* lifecycleStore,
    FyreElementRegistry* elementRegistry,
    FyreImageLoader* imageLoader,
    QObject* parent)
    : QObject(parent)
    , m_host(host)
    , m_tabId(tabId)
    , m_fontRegistry(fontRegistry)
    , m_lifecycleStore(lifecycleStore)
    , m_imageLoader(imageLoader != nullptr ? imageLoader : &FyreImageLoader::shared())
    , m_store(elementRegistry)
    , m_geometry(host != nullptr ? host->geometrySnapshot(tabId) : std::make_shared<GeometrySnapshot>())
    , m_layoutNotifyTimer(new QTimer(this))
    , m_navigation(new FyreNavigationCoordinator(this)) {
    if (!m_geometry) {
        m_geometry = std::make_shared<GeometrySnapshot>();
    }
    m_activeDialog.insert(QStringLiteral("active"), false);
    m_lifecycleTemplateVariant.insert(QStringLiteral("active"), false);

    m_layoutNotifyTimer->setSingleShot(true);
    m_layoutNotifyTimer->setInterval(0);
    connect(m_layoutNotifyTimer, &QTimer::timeout, this, [this]() {
        if (m_host != nullptr && m_isActiveTab) {
            m_host->notifyLayoutUpdated(m_tabId);
        }
        emit geometryUpdated();
    });

    if (m_fontRegistry != nullptr) {
        connect(m_fontRegistry, &FyreFontRegistry::fontLoaded, this,
            [this](const QString& family, const QString& sourceNodeIdStr) {
                bool ok = false;
                const NodeId nid = parseNodeIdString(sourceNodeIdStr, &ok);
                if (ok && nid != kInvalidNodeId) {
                    dispatchCustomEvent(nid, QStringLiteral("load"),
                        QVariantMap{{QStringLiteral("family"), family}});
                }
                if (m_store.rootId().has_value()) {
                    refreshFromStore();
                }
            });
        connect(m_fontRegistry, &FyreFontRegistry::fontLoadFailed, this,
            [this](const QString& family, const QString& errorMessage, const QString& sourceNodeIdStr) {
                bool ok = false;
                const NodeId nid = parseNodeIdString(sourceNodeIdStr, &ok);
                if (ok && nid != kInvalidNodeId) {
                    dispatchCustomEvent(nid, QStringLiteral("error"),
                        QVariantMap{
                            {QStringLiteral("family"), family},
                            {QStringLiteral("message"), errorMessage},
                        });
                }
            });
    }
}

FyreTabSession::~FyreTabSession() {
    clearNodeProxies();
}

void FyreTabSession::clearNodeProxies() {
    for (auto it = m_nodeProxies.begin(); it != m_nodeProxies.end(); ++it) {
        if (FyreNodeProxy* proxy = it.value()) {
            proxy->deleteLater();
        }
    }
    m_nodeProxies.clear();
}

QString FyreTabSession::rootNodeId() const {
    return nodeIdToString(rawRootNodeId());
}

QString FyreTabSession::focusedNodeId() const {
    return nodeIdToString(rawFocusedNodeId());
}

NodeId FyreTabSession::rawRootNodeId() const {
    return m_store.rootId().value_or(kInvalidNodeId);
}

NodeId FyreTabSession::rawFocusedNodeId() const {
    return m_store.focusedNodeId().value_or(kInvalidNodeId);
}

QVariantMap FyreTabSession::rootNodeVariant() const {
    return m_store.serializeRoot(m_lifecycleContext, m_fontRegistry.data());
}

QVariantList FyreTabSession::diagnosticsVariant() const {
    QVariantList list;
    const auto& diags = m_store.diagnostics();
    list.reserve(diags.size());
    for (const auto& d : diags) {
        QVariantMap item;
        item.insert(QStringLiteral("severity"), toWireString(d.severity));
        item.insert(QStringLiteral("code"), d.code);
        item.insert(QStringLiteral("message"), d.message);
        item.insert(QStringLiteral("nodeId"),
            d.nodeId.has_value() ? QVariant(nodeIdToString(*d.nodeId)) : QVariant());
        list.append(item);
    }
    return list;
}

std::optional<TabHistory> FyreTabSession::queryHostTabHistory() const {
    if (auto* mock = dynamic_cast<const CraneMockHost*>(m_host)) {
        return mock->queryTabHistory(m_tabId);
    }
    return std::nullopt;
}

int FyreTabSession::historyDepth() const {
    if (const auto h = queryHostTabHistory(); h.has_value()) {
        return static_cast<int>(h->urls.size());
    }
    return m_navigation != nullptr ? m_navigation->stackDepth() : 0;
}

bool FyreTabSession::canGoBack() const {
    if (const auto h = queryHostTabHistory(); h.has_value()) {
        return h->currentIndex > 0;
    }
    return m_navigation != nullptr && m_navigation->stackDepth() > 1;
}

bool FyreTabSession::canGoForward() const {
    if (const auto h = queryHostTabHistory(); h.has_value()) {
        return h->currentIndex >= 0 && static_cast<size_t>(h->currentIndex + 1) < h->urls.size();
    }
    return false;
}

QStringList FyreTabSession::historyEntries() const {
    QStringList out;
    if (const auto h = queryHostTabHistory(); h.has_value()) {
        out.reserve(static_cast<qsizetype>(h->urls.size()));
        for (const auto& u : h->urls) {
            out.append(toQString(u));
        }
        return out;
    }
    if (m_navigation != nullptr) {
        for (const auto& e : m_navigation->entries()) {
            out.append(e.url);
        }
    }
    return out;
}

int FyreTabSession::historyIndex() const {
    if (const auto h = queryHostTabHistory(); h.has_value()) {
        return std::max(0, static_cast<int>(h->currentIndex));
    }
    return std::max(0, historyDepth() - 1);
}

QString FyreTabSession::connectionState() const {
    return connectionStateToWireString(m_connectionState);
}

bool FyreTabSession::isOffline() const {
    return m_networkOffline || m_connectionState.tag == ConnectionStateTag::Disconnected;
}

void FyreTabSession::setActiveTabFlag(bool active) {
    m_isActiveTab = active;
}

void FyreTabSession::setLifecycleActionHandler(std::function<void(const QString&)> handler) {
    m_lifecycleActionHandler = std::move(handler);
}

void FyreTabSession::setReducedMotion(bool reduced) {
    if (m_reducedMotion != reduced) {
        m_reducedMotion = reduced;
        emit environmentChanged();
    }
}

void FyreTabSession::setNetworkOffline(bool offline) {
    if (m_networkOffline != offline) {
        m_networkOffline = offline;
        emit connectionStateChanged();
    }
}

void FyreTabSession::shrinkForMemoryPressure(bool aggressive) {
    m_store.shrinkIfNeeded();
    if (m_navigation != nullptr && aggressive) {
        m_navigation->shrinkSnapshots();
    }
}

FyreNodeProxy* FyreTabSession::nodeProxy(const QString& nodeId) {
    bool ok = false;
    const NodeId nid = parseNodeIdString(nodeId, &ok);
    if (!ok || nid == kInvalidNodeId) {
        return nullptr;
    }
    return nodeProxy(nid);
}

FyreNodeProxy* FyreTabSession::nodeProxy(NodeId nodeId) {
    if (nodeId == kInvalidNodeId) {
        return nullptr;
    }
    const FyreNode* n = m_store.node(nodeId);
    if (n == nullptr) {
        return nullptr;
    }
    if (const auto it = m_nodeProxies.constFind(nodeId); it != m_nodeProxies.cend()) {
        return it.value();
    }

    auto* proxy = new FyreNodeProxy(
        nodeId,
        [this](NodeId id) {
            return m_store.serializeNode(id, m_lifecycleContext, m_fontRegistry.data(), false);
        },
        this);
    QJSEngine::setObjectOwnership(proxy, QJSEngine::CppOwnership);
    proxy->syncChildren(n->children);
    m_nodeProxies.insert(nodeId, proxy);
    return proxy;
}

void FyreTabSession::applyCommit(const RenderCommit& commit) {
    QElapsedTimer timer;
    timer.start();

    const auto prevFocus = m_store.focusedNodeId();
    const FyreStoreApplyResult res = m_store.applyCommit(commit, m_geometry.get(), m_reducedMotion);

    if (res.bridgeResult.ignoredDuplicate) {
        return;
    }

    if (!res.bridgeResult.applied) {
        if (res.bridgeResult.needsResync && !m_inResync && m_host != nullptr) {
            m_inResync = true;
            m_store.resetSequence();
            m_host->requestResync(m_tabId);
            m_inResync = false;
        }
        emit stateChanged();
        return;
    }

    if (res.bridgeResult.documentReset) {
        clearNodeProxies();
        ++m_rootGeneration;
        if (m_lastViewport.width > 0.0 && m_lastViewport.height > 0.0) {
            m_geometry->updateViewport(m_lastViewport);
        }
    } else {
        for (NodeId rid : res.bridgeResult.removedNodes) {
            if (auto it = m_nodeProxies.find(rid); it != m_nodeProxies.end()) {
                if (FyreNodeProxy* p = it.value()) {
                    p->deleteLater();
                }
                m_nodeProxies.erase(it);
            }
        }

        // Update ONLY child models whose children list changed
        for (NodeId cidParent : res.childListChangedNodes) {
            if (FyreNodeProxy* p = m_nodeProxies.value(cidParent, nullptr)) {
                if (const FyreNode* n = m_store.node(cidParent)) {
                    p->syncChildren(n->children);
                }
            }
        }

        // Notify ONLY affected per-node proxies (O(changed_nodes), ZERO whole-tree storm!)
        for (NodeId aid : res.affectedNodes) {
            if (FyreNodeProxy* p = m_nodeProxies.value(aid, nullptr)) {
                p->invalidate();
            }
        }

        if (!res.bridgeResult.removedNodes.empty()) {
            scheduleLayoutNotification();
        }
    }

    ++m_dataVersion;
    m_lastCommitMs = static_cast<double>(timer.nsecsElapsed()) / 1'000'000.0;

    if (m_store.focusedNodeId() != prevFocus) {
        emit focusChanged();
    }

    if (const auto latestScroll = m_store.latestScrollCommand();
        latestScroll.has_value() && latestScroll->sequence > m_lastScrollSeq) {
        m_lastScrollSeq = latestScroll->sequence;
        m_latestScrollCommand = latestScroll->toVariantMap();
        emit scrollCommandChanged();
    }

    emit stateChanged();
}

void FyreTabSession::refreshFromStore() {
    for (FyreNodeProxy* p : std::as_const(m_nodeProxies)) {
        if (p != nullptr) {
            p->invalidate();
        }
    }
    ++m_dataVersion;
    emit stateChanged();
}

// ---- QML string-encoded NodeId slots (lossless 64-bit) ----

QVariantMap FyreTabSession::nodeVariant(const QString& nodeId) const {
    bool ok = false;
    const NodeId nid = parseNodeIdString(nodeId, &ok);
    return ok ? nodeVariant(nid) : QVariantMap{};
}

QStringList FyreTabSession::childIds(const QString& nodeId) const {
    bool ok = false;
    const NodeId nid = parseNodeIdString(nodeId, &ok);
    return ok ? childIds(nid) : QStringList{};
}

void FyreTabSession::activate(const QString& nodeId) {
    bool ok = false;
    const NodeId nid = parseNodeIdString(nodeId, &ok);
    if (ok) {
        activate(nid);
    }
}

void FyreTabSession::editControl(const QString& nodeId, const QString& kind, const QVariant& value) {
    bool ok = false;
    const NodeId nid = parseNodeIdString(nodeId, &ok);
    if (ok) {
        editControl(nid, kind, value);
    }
}

void FyreTabSession::dispatchCustomEvent(const QString& nodeId, const QString& name, const QVariantMap& payload) {
    bool ok = false;
    const NodeId nid = parseNodeIdString(nodeId, &ok);
    if (ok) {
        dispatchCustomEvent(nid, name, payload);
    }
}

bool FyreTabSession::dispatchCustomEventJson(const QString& nodeId, const QString& name, const QString& detailJson) {
    bool ok = false;
    const NodeId nid = parseNodeIdString(nodeId, &ok);
    return ok && dispatchCustomEventJson(nid, name, detailJson);
}

void FyreTabSession::dispatchKeyEvent(
    const QString& nodeId,
    const QString& key,
    const QString& code,
    bool isDown,
    quint32 modifiers) {
    bool ok = false;
    const NodeId nid = parseNodeIdString(nodeId, &ok);
    dispatchKeyEvent(ok ? nid : kInvalidNodeId, key, code, isDown, modifiers);
}

void FyreTabSession::dispatchImeEvent(const QString& nodeId, const QString& phase, const QString& text) {
    bool ok = false;
    const NodeId nid = parseNodeIdString(nodeId, &ok);
    if (ok) {
        dispatchImeEvent(nid, phase, text);
    }
}

void FyreTabSession::setFocus(const QString& nodeId, bool focused) {
    bool ok = false;
    const NodeId nid = parseNodeIdString(nodeId, &ok);
    setFocus(ok ? nid : kInvalidNodeId, focused);
}

void FyreTabSession::setHover(const QString& nodeId, bool hovered) {
    bool ok = false;
    const NodeId nid = parseNodeIdString(nodeId, &ok);
    if (ok) {
        setHover(nid, hovered);
    }
}

void FyreTabSession::reportViewLoadError(const QString& nodeId, const QString& tagName, const QString& errorMessage) {
    bool ok = false;
    const NodeId nid = parseNodeIdString(nodeId, &ok);
    reportViewLoadError(ok ? nid : kInvalidNodeId, tagName, errorMessage);
}

void FyreTabSession::loadFontFaceNode(
    const QString& nodeId,
    const QString& family,
    const QString& src,
    const QString& weight,
    const QString& style,
    const QString& display) {
    bool ok = false;
    const NodeId nid = parseNodeIdString(nodeId, &ok);
    loadFontFaceNode(ok ? nid : kInvalidNodeId, family, src, weight, style, display);
}

void FyreTabSession::reportNodeGeometry(
    const QString& nodeId,
    double x,
    double y,
    double width,
    double height,
    bool visible,
    double zIndex,
    const QString& renderedText) {
    bool ok = false;
    const NodeId nid = parseNodeIdString(nodeId, &ok);
    if (ok) {
        reportNodeGeometry(nid, x, y, width, height, visible, zIndex, renderedText);
    }
}

void FyreTabSession::removeNodeGeometry(const QString& nodeId) {
    bool ok = false;
    const NodeId nid = parseNodeIdString(nodeId, &ok);
    if (ok) {
        removeNodeGeometry(nid);
    }
}

QVariantMap FyreTabSession::nodeGeometry(const QString& nodeId) const {
    bool ok = false;
    const NodeId nid = parseNodeIdString(nodeId, &ok);
    return ok ? nodeGeometry(nid) : QVariantMap{{QStringLiteral("found"), false}};
}

void FyreTabSession::reportScrollMetrics(
    const QString& nodeId,
    double contentWidth,
    double contentHeight,
    double offsetX,
    double offsetY,
    double viewportWidth,
    double viewportHeight) {
    bool ok = false;
    const NodeId nid = parseNodeIdString(nodeId, &ok);
    if (ok) {
        reportScrollMetrics(nid, contentWidth, contentHeight, offsetX, offsetY, viewportWidth, viewportHeight);
    }
}

void FyreTabSession::notifyAccessibilityAnnouncement(const QString& nodeId, const QString& message) {
    bool ok = false;
    const NodeId nid = parseNodeIdString(nodeId, &ok);
    notifyAccessibilityAnnouncement(ok ? nid : kInvalidNodeId, message);
}

// ---- C++ uint64_t NodeId implementations ----

QVariantMap FyreTabSession::nodeVariant(NodeId nodeId) const {
    return m_store.serializeNode(nodeId, m_lifecycleContext, m_fontRegistry.data(), false);
}

QStringList FyreTabSession::childIds(NodeId nodeId) const {
    return m_store.childIdsStrings(nodeId);
}

void FyreTabSession::activate(NodeId nodeId) {
    if (m_host == nullptr) {
        return;
    }
    const FyreNode* node = m_store.node(nodeId);
    if (node == nullptr) {
        FyreDiagnostics::shared().emitDiagnostic(
            DiagnosticSeverity::Warning,
            DiagnosticCodes::kEventStaleNode,
            QStringLiteral("Ignored activate() on stale/unknown nodeId %1.").arg(nodeIdToString(nodeId)),
            nodeId);
        return;
    }

    const QString lifecycleAction = node->attributes.value(QStringLiteral("action")).trimmed();
    if (!lifecycleAction.isEmpty()
        && (lifecycleAction == QLatin1StringView("retry")
            || lifecycleAction == QLatin1StringView("reload")
            || lifecycleAction == QLatin1StringView("back")
            || lifecycleAction == QLatin1StringView("dismiss"))) {
        triggerLifecycleAction(lifecycleAction);
        return;
    }

    if (node->canonicalTag == QLatin1StringView("Link")
        || node->canonicalTag == QLatin1StringView("NavigationLink")) {
        QString href = node->attributes.value(QStringLiteral("href")).trimmed();
        if (href.isEmpty()) {
            href = node->attributes.value(QStringLiteral("destination")).trimmed();
        }
        if (!href.isEmpty()) {
            const auto safeLink = fyre::bridge::sanitizeUrl(toStdString(href), UrlContext::Link);
            if (!safeLink.has_value()) {
                const QString msg = QStringLiteral("Blocked unsafe link target '%1'.").arg(href);
                FyreDiagnostics::shared().emitDiagnostic(
                    DiagnosticSeverity::Warning, DiagnosticCodes::kNavigationBlocked, msg, nodeId);
                return;
            }
            const QString safeStr = toQString(*safeLink);
            if (safeStr.startsWith(QLatin1StringView("mailto:"), Qt::CaseInsensitive)
                || safeStr.startsWith(QLatin1StringView("tel:"), Qt::CaseInsensitive)) {
                QDesktopServices::openUrl(QUrl(safeStr));
                return;
            }
            navigate(safeStr);
            return;
        }
    }

    m_host->dispatchInput(m_tabId, InputEvent::activate(nodeId));
}

void FyreTabSession::editControl(NodeId nodeId, const QString& kind, const QVariant& value) {
    if (m_host == nullptr || nodeId == kInvalidNodeId) {
        return;
    }
    const QString k = kind.trimmed().toLower();
    ControlState state;
    if (k == QLatin1StringView("bool") || k == QLatin1StringView("boolean") || k == QLatin1StringView("checked")) {
        state = ControlState::checked(value.toBool());
    } else if (k == QLatin1StringView("number") || k == QLatin1StringView("double")
               || k == QLatin1StringView("int") || k == QLatin1StringView("numeric")) {
        const double num = value.toDouble();
        state = ControlState::numeric(std::isfinite(num) ? num : 0.0);
    } else if (k == QLatin1StringView("selection")) {
        std::vector<std::string> vals;
        if (value.typeId() == QMetaType::QStringList) {
            for (const QString& s : value.toStringList()) {
                vals.push_back(toStdString(s));
            }
        } else {
            vals.push_back(toStdString(value.toString()));
        }
        state = ControlState::selection(std::move(vals));
    } else if (k == QLatin1StringView("date")) {
        state = ControlState::date(toStdString(value.toString()));
    } else if (k == QLatin1StringView("multi_date") || k == QLatin1StringView("multidate")) {
        std::vector<std::string> vals;
        for (const QString& s : value.toStringList()) {
            vals.push_back(toStdString(s));
        }
        state = ControlState::multiDate(std::move(vals));
    } else if (k == QLatin1StringView("color")) {
        state = ControlState::color(toStdString(value.toString()));
    } else {
        state = ControlState::text(toStdString(value.toString()));
    }

    // Strict unidirectional flow: record monotonic editRevision & local draft WITHOUT mutating DOM attributes!
    const uint64_t editRevision = m_store.recordLocalControlEdit(nodeId, state);
    if (FyreNodeProxy* proxy = m_nodeProxies.value(nodeId, nullptr)) {
        proxy->invalidate();
    }
    m_host->dispatchInput(m_tabId, InputEvent::editControl(nodeId, std::move(state), editRevision));
}

void FyreTabSession::dispatchCustomEvent(NodeId nodeId, const QString& name, const QVariantMap& payload) {
    if (m_host == nullptr || nodeId == kInvalidNodeId) {
        return;
    }
    std::string detailJson;
    if (!payload.isEmpty()) {
        const QByteArray bytes = QJsonDocument(QJsonObject::fromVariantMap(payload)).toJson(QJsonDocument::Compact);
        detailJson.assign(bytes.constData(), static_cast<size_t>(bytes.size()));
    }
    m_host->dispatchInput(m_tabId, InputEvent::customEvent(nodeId, toStdString(name), std::move(detailJson)));
}

bool FyreTabSession::dispatchCustomEventJson(NodeId nodeId, const QString& name, const QString& detailJson) {
    if (m_host == nullptr || nodeId == kInvalidNodeId) {
        return false;
    }
    const QString trimmed = detailJson.trimmed();
    if (!trimmed.isEmpty()) {
        QJsonParseError err{};
        const QByteArray wrapped = "[" + trimmed.toUtf8() + "]";
        const QJsonDocument doc = QJsonDocument::fromJson(wrapped, &err);
        if (err.error != QJsonParseError::NoError || !doc.isArray() || doc.array().size() != 1) {
            const QString msg = QStringLiteral(
                "Invalid JSON payload for custom event '%1' on node %2: %3")
                                    .arg(name, nodeIdToString(nodeId), err.errorString());
            FyreDiagnostics::shared().emitDiagnostic(
                DiagnosticSeverity::Error, DiagnosticCodes::kEventPayloadInvalid, msg, nodeId);
            m_store.appendRuntimeDiagnostic(Diagnostic{
                DiagnosticSeverity::Error,
                QString(DiagnosticCodes::kEventPayloadInvalid),
                msg,
                nodeId,
            });
            emit stateChanged();
            return false;
        }
    }
    m_host->dispatchInput(m_tabId, InputEvent::customEvent(nodeId, toStdString(name), toStdString(trimmed)));
    return true;
}

void FyreTabSession::dispatchKeyEvent(
    NodeId nodeId,
    const QString& key,
    const QString& code,
    bool isDown,
    quint32 modifiers) {
    if (m_host == nullptr) {
        return;
    }
    const std::optional<NodeId> target = (nodeId != kInvalidNodeId) ? std::optional(nodeId) : std::nullopt;
    m_host->dispatchInput(
        m_tabId, InputEvent::keyEvent(target, toStdString(key), toStdString(code), isDown, modifiers));
}

void FyreTabSession::dispatchImeEvent(NodeId nodeId, const QString& phase, const QString& text) {
    if (m_host == nullptr || nodeId == kInvalidNodeId) {
        return;
    }
    const QString low = phase.trimmed().toLower();
    ImePhase imePhase = ImePhase::Update;
    if (low == QLatin1StringView("start") || low == QLatin1StringView("begin")) {
        imePhase = ImePhase::Start;
        m_store.setImeComposing(nodeId, true);
    } else if (low == QLatin1StringView("end") || low == QLatin1StringView("commit")) {
        imePhase = ImePhase::End;
        m_store.setImeComposing(nodeId, false);
    } else if (low == QLatin1StringView("cancel")) {
        imePhase = ImePhase::Cancel;
        m_store.setImeComposing(nodeId, false);
    } else {
        m_store.setImeComposing(nodeId, true);
    }
    m_host->dispatchInput(m_tabId, InputEvent::imeEvent(nodeId, imePhase, toStdString(text)));
}

void FyreTabSession::setFocus(NodeId nodeId, bool focused) {
    if (m_host == nullptr) {
        return;
    }
    const std::optional<NodeId> target = (focused && nodeId != kInvalidNodeId)
        ? std::optional(nodeId)
        : std::nullopt;
    m_host->dispatchInput(m_tabId, InputEvent::focusEvent(target));
}

void FyreTabSession::setHover(NodeId nodeId, bool hovered) {
    if (m_host == nullptr || nodeId == kInvalidNodeId) {
        return;
    }
    m_host->dispatchInput(m_tabId, InputEvent::hoverEvent(nodeId, hovered));
}

void FyreTabSession::respondDialog(bool accepted, const QString& text) {
    if (m_host == nullptr || m_pendingDialogQueue.empty()) {
        return;
    }
    const DialogRequest front = m_pendingDialogQueue.front();
    m_pendingDialogQueue.pop_front();
    rebuildPendingDialogsVariant();

    DialogResponse resp;
    resp.accepted = accepted;
    if (accepted && front.kind == DialogKind::Prompt) {
        resp.text = toStdString(text);
    }
    m_host->respondDialog(front.id, resp);
}

void FyreTabSession::triggerLifecycleAction(const QString& action) {
    const QString act = action.trimmed().toLower();
    emit lifecycleActionTriggered(act);

    if (m_lifecycleActionHandler) {
        m_lifecycleActionHandler(act);
        return;
    }

    if (m_host == nullptr) {
        return;
    }
    if (act == QLatin1StringView("retry") || act == QLatin1StringView("reload")) {
        m_host->reload(m_tabId);
    } else if (act == QLatin1StringView("back")) {
        goBack();
    } else if (act == QLatin1StringView("dismiss")) {
        m_lifecycleTemplateVariant = QVariantMap{{QStringLiteral("active"), false}};
        emit lifecycleChanged();
        if (m_navigation != nullptr) {
            m_navigation->dismissErrorBanner();
        }
    }
}

void FyreTabSession::navigate(const QString& path) {
    if (m_host == nullptr) {
        return;
    }
    const auto safeUrl = fyre::bridge::sanitizeUrl(toStdString(path), UrlContext::Navigation);
    if (!safeUrl.has_value()) {
        const QString msg = QStringLiteral("Blocked unsafe navigation target '%1'.").arg(path);
        FyreDiagnostics::shared().emitDiagnostic(
            DiagnosticSeverity::Warning, DiagnosticCodes::kNavigationBlocked, msg);
        if (m_navigation != nullptr) {
            m_navigation->showErrorBanner(QString(DiagnosticCodes::kNavigationBlocked), msg, path, 403);
        }
        return;
    }
    m_host->navigate(m_tabId, *safeUrl);
}

void FyreTabSession::goBack() {
    if (!goHistory(-1)) {
        // goHistory already emitted FYRE-NAV-002
    }
}

void FyreTabSession::goForward() {
    if (!goHistory(1)) {
        // goHistory already emitted FYRE-NAV-002
    }
}

bool FyreTabSession::goHistory(int delta) {
    if (m_host == nullptr) {
        return false;
    }
    if (delta == 0 || std::abs(delta) > kMaxHistoryDelta) {
        const QString msg = QStringLiteral("History delta %1 exceeds allowed bounds [-%2, +%2].")
            .arg(delta).arg(kMaxHistoryDelta);
        FyreDiagnostics::shared().emitDiagnostic(
            DiagnosticSeverity::Warning, DiagnosticCodes::kNavigationBounds, msg);
        if (m_navigation != nullptr) {
            m_navigation->showErrorBanner(QString(DiagnosticCodes::kNavigationBounds), msg);
        }
        return false;
    }
    if (const auto hist = queryHostTabHistory(); hist.has_value()) {
        const int64_t target = static_cast<int64_t>(hist->currentIndex) + static_cast<int64_t>(delta);
        if (target < 0 || target >= static_cast<int64_t>(hist->urls.size())) {
            const QString msg = QStringLiteral("History delta %1 is out of bounds.").arg(delta);
            FyreDiagnostics::shared().emitDiagnostic(
                DiagnosticSeverity::Warning, DiagnosticCodes::kNavigationBounds, msg);
            if (m_navigation != nullptr) {
                m_navigation->showErrorBanner(QString(DiagnosticCodes::kNavigationBounds), msg);
            }
            return false;
        }
    }
    m_host->goHistory(m_tabId, static_cast<int64_t>(delta));
    return true;
}

void FyreTabSession::reload() {
    if (m_host != nullptr) {
        m_host->reload(m_tabId);
    }
}

void FyreTabSession::popToRoot() {
    if (m_host == nullptr) {
        return;
    }
    if (const auto hist = queryHostTabHistory(); hist.has_value() && hist->currentIndex > 0) {
        m_host->goHistory(m_tabId, -static_cast<int64_t>(hist->currentIndex));
    }
}

void FyreTabSession::reportViewLoadError(NodeId nodeId, const QString& tagName, const QString& errorMessage) {
    const QString msg = QStringLiteral("Custom view <%1> failed to load and was fault-isolated: %2")
                            .arg(tagName, errorMessage);
    const std::optional<NodeId> optId = (nodeId != kInvalidNodeId) ? std::optional(nodeId) : std::nullopt;
    FyreDiagnostics::shared().emitDiagnostic(
        DiagnosticSeverity::Error, DiagnosticCodes::kViewFaultIsolated, msg, optId);
    m_store.appendRuntimeDiagnostic(Diagnostic{
        DiagnosticSeverity::Error,
        QString(DiagnosticCodes::kViewFaultIsolated),
        msg,
        optId,
    });
    emit stateChanged();
}

void FyreTabSession::loadFontFaceNode(
    NodeId nodeId,
    const QString& family,
    const QString& src,
    const QString& weight,
    const QString& style,
    const QString& /*display*/) {
    if (m_fontRegistry == nullptr || family.trimmed().isEmpty()) {
        return;
    }
    m_fontRegistry->registerFromAttributes(family, src, weight, style, nodeId);
}

void FyreTabSession::scheduleLayoutNotification() {
    if (m_layoutNotifyTimer != nullptr && !m_layoutNotifyTimer->isActive()) {
        m_layoutNotifyTimer->start();
    }
}

void FyreTabSession::reportNodeGeometry(
    NodeId nodeId,
    double x,
    double y,
    double width,
    double height,
    bool visible,
    double zIndex,
    const QString& renderedText) {
    if (nodeId == kInvalidNodeId) {
        return;
    }
    const auto safe = [](double v) { return std::isfinite(v) ? v : 0.0; };
    const Rect r{safe(x), safe(y), std::max(0.0, safe(width)), std::max(0.0, safe(height))};
    const std::string textUtf8 = toStdString(renderedText);
    const std::optional<std::string_view> textOpt = textUtf8.empty()
        ? std::nullopt
        : std::optional<std::string_view>(textUtf8);
    const int64_t zOrd = static_cast<int64_t>(std::llround(safe(zIndex)));
    m_geometry->updateNode(nodeId, r, visible, zOrd, std::nullopt, textOpt);
    scheduleLayoutNotification();
}

void FyreTabSession::removeNodeGeometry(NodeId nodeId) {
    if (nodeId == kInvalidNodeId) {
        return;
    }
    m_geometry->removeNode(nodeId);
    scheduleLayoutNotification();
}

QVariantMap FyreTabSession::nodeGeometry(NodeId nodeId) const {
    if (nodeId == kInvalidNodeId) {
        return QVariantMap{{QStringLiteral("found"), false}};
    }
    const auto box = m_geometry->layoutBox(nodeId);
    if (!box.has_value()) {
        return QVariantMap{{QStringLiteral("found"), false}};
    }
    return QVariantMap{
        {QStringLiteral("found"), true},
        {QStringLiteral("x"), box->x},
        {QStringLiteral("y"), box->y},
        {QStringLiteral("width"), box->width},
        {QStringLiteral("height"), box->height},
        {QStringLiteral("visible"), m_geometry->isRendered(nodeId)},
    };
}

void FyreTabSession::reportScrollMetrics(
    NodeId nodeId,
    double contentWidth,
    double contentHeight,
    double offsetX,
    double offsetY,
    double viewportWidth,
    double viewportHeight) {
    if (nodeId == kInvalidNodeId) {
        return;
    }
    const auto safe = [](double v) { return std::isfinite(v) ? v : 0.0; };
    const ScrollMetrics sm{
        safe(offsetX),
        safe(offsetY),
        std::max(0.0, safe(contentWidth)),
        std::max(0.0, safe(contentHeight)),
        std::max(0.0, safe(viewportWidth)),
        std::max(0.0, safe(viewportHeight)),
    };
    m_geometry->updateScroll(nodeId, sm);
    scheduleLayoutNotification();
}

void FyreTabSession::updateViewportMetrics(
    double width,
    double height,
    double devicePixelRatio,
    double refreshHz) {
    if (m_host == nullptr) {
        return;
    }
    if (m_envMonitor != nullptr) {
        m_envMonitor->setStageViewportOwned(true);
        if (refreshHz <= 0.0 || std::abs(refreshHz - 60.0) < 0.01) {
            refreshHz = m_envMonitor->currentRefreshRateHz();
        }
    }
    const ViewportMetrics vp{
        std::max(1.0, std::isfinite(width) ? width : 1280.0),
        std::max(1.0, std::isfinite(height) ? height : 720.0),
        std::max(1.0, std::isfinite(devicePixelRatio) ? devicePixelRatio : 1.0),
        std::max(24.0, std::isfinite(refreshHz) ? refreshHz : 60.0),
    };
    if (std::abs(m_lastViewport.width - vp.width) < 0.5
        && std::abs(m_lastViewport.height - vp.height) < 0.5
        && std::abs(m_lastViewport.scaleFactor - vp.scaleFactor) < 0.01) {
        return;
    }
    m_lastViewport = vp;
    m_geometry->updateViewport(vp);
    m_host->setViewport(m_tabId, vp);
    if (m_envMonitor != nullptr) {
        m_host->setCssEnv(m_tabId, m_envMonitor->cssEnv());
    }
}

void FyreTabSession::notifyAccessibilityAnnouncement(NodeId nodeId, const QString& message) {
    if (message.trimmed().isEmpty()) {
        return;
    }
    if (QAccessible::isActive()) {
        QAccessibleEvent ev(this, QAccessible::Alert);
        QAccessible::updateAccessibility(&ev);
    }
    emit accessibilityAnnouncement(nodeIdToString(nodeId), message);
}

void FyreTabSession::handleHostNavigation(const NavigationEvent& event) {
    m_currentUrl = toQString(event.url);
    if (event.title.has_value() && !event.title->empty()) {
        m_pageTitle = toQString(*event.title);
        m_store.setTitle(m_pageTitle);
    }
    if (m_connectionState.tag != ConnectionStateTag::Connected) {
        m_connectionState = ConnectionState::connected();
        emit connectionStateChanged();
    }
    m_lifecycleContext = {};
    if (m_lifecycleTemplateVariant.value(QStringLiteral("active")).toBool()) {
        m_lifecycleTemplateVariant = QVariantMap{{QStringLiteral("active"), false}};
        emit lifecycleChanged();
    }

    const QVariantMap newSnapshot = m_store.createFrozenSnapshot(m_lifecycleContext, m_fontRegistry.data());
    if (m_navigation != nullptr) {
        m_navigation->applyNavigationEvent(event, m_lastCommittedSnapshot, newSnapshot);
    }
    m_lastCommittedSnapshot = newSnapshot;
    emit navigationStateChanged();
    emit stateChanged();
}

void FyreTabSession::handleHostNavigationFailure(const NavigationFailure& failure) {
    const QString failedUrl = toQString(failure.url);
    const QString errMsg = toQString(failure.message);
    const int statusCode = failure.statusCode.has_value() ? static_cast<int>(*failure.statusCode) : 0;

    m_lifecycleContext.errorMessage = errMsg;
    m_lifecycleContext.statusCode = statusCode;
    m_lifecycleContext.failedURL = failedUrl;

    const QString code = (statusCode == 403)
        ? QString(DiagnosticCodes::kNavigationBlocked)
        : QString(DiagnosticCodes::kNavigationRouteFailed);
    FyreDiagnostics::shared().emitDiagnostic(
        DiagnosticSeverity::Warning, code,
        errMsg.isEmpty() ? QStringLiteral("Navigation to '%1' failed.").arg(failedUrl) : errMsg);

    const LifecycleKind kind = failure.isOffline ? LifecycleKind::Disconnected : LifecycleKind::Error;
    const ConnectionState nextConn = failure.isOffline
        ? ConnectionState::disconnected(failure.message)
        : ConnectionState::error(failure);
    if (m_connectionState.tag != nextConn.tag) {
        m_connectionState = nextConn;
        emit connectionStateChanged();
    }

    QString originSource = !failedUrl.isEmpty() ? failedUrl : m_currentUrl;
    if (originSource.startsWith(u'/')) {
        originSource = QStringLiteral("https://fyre.local") + originSource;
    }
    showLifecycleOverlay(kind, originSource, errMsg, statusCode, failedUrl);

    const bool overlayActive = m_lifecycleTemplateVariant.value(QStringLiteral("active")).toBool();
    if (m_navigation != nullptr) {
        if (overlayActive) {
            m_navigation->dismissErrorBanner();
        } else {
            m_navigation->applyNavigationFailure(failure);
        }
    }
    emit navigationStateChanged();
}

void FyreTabSession::showLifecycleOverlay(
    LifecycleKind kind,
    const QString& originUrl,
    const QString& errorMessage,
    int statusCode,
    const QString& failedUrl) {
    if (m_lifecycleStore == nullptr) {
        return;
    }

    QString resolvedOriginUrl = originUrl;
    if (resolvedOriginUrl.startsWith(u'/')) {
        resolvedOriginUrl = QStringLiteral("https://fyre.local") + resolvedOriginUrl;
    }
    const auto resolved = m_lifecycleStore->resolve(kind, toStdString(resolvedOriginUrl));
    const QString presStr = lifecyclePresentationToWireString(resolved.presentation, kind);
    const bool showOverlay = (presStr == QLatin1StringView("overlay"))
        || (presStr == QLatin1StringView("replace") && m_store.rootId().has_value());

    QVariantMap out;
    out.insert(QStringLiteral("active"), showOverlay || !m_store.rootId().has_value());
    out.insert(QStringLiteral("kind"), lifecycleKindToWireString(kind));
    out.insert(QStringLiteral("tier"), lifecycleTierToWireString(resolved.tier));
    out.insert(QStringLiteral("presentation"), presStr);
    out.insert(QStringLiteral("origin"), toQString(fyre::bridge::normalizeOrigin(toStdString(resolvedOriginUrl))));
    out.insert(QStringLiteral("errorMessage"), errorMessage);
    out.insert(QStringLiteral("statusCode"), statusCode);
    out.insert(QStringLiteral("failedURL"), failedUrl);

    if (resolved.rootNode.has_value()) {
        out.insert(
            QStringLiteral("root"),
            FyreStore::serializeSubtreeNode(*resolved.rootNode, m_lifecycleContext, m_fontRegistry.data()));
    }

    m_lifecycleTemplateVariant = out;
    emit lifecycleChanged();
}

void FyreTabSession::handleHostDialogRequest(const DialogRequest& request) {
    m_pendingDialogQueue.push_back(request);
    rebuildPendingDialogsVariant();
}

void FyreTabSession::handleHostConnectionState(const ConnectionState& state) {
    m_connectionState = state;
    if (state.tag == ConnectionStateTag::Disconnected) {
        const QString reason = state.reason.has_value()
            ? toQString(*state.reason)
            : QStringLiteral("Connection lost");
        m_lifecycleContext.errorMessage = reason;
        showLifecycleOverlay(LifecycleKind::Disconnected, m_currentUrl, reason, 0, m_currentUrl);
    } else if (state.tag == ConnectionStateTag::Connected) {
        if (m_lifecycleTemplateVariant.value(QStringLiteral("active")).toBool()
            && m_lifecycleTemplateVariant.value(QStringLiteral("kind")).toString() == QLatin1StringView("disconnected")) {
            m_lifecycleTemplateVariant = QVariantMap{{QStringLiteral("active"), false}};
            emit lifecycleChanged();
        }
    } else if (state.tag == ConnectionStateTag::Error) {
        handleHostNavigationFailure(state.failure);
    }
    emit connectionStateChanged();
}

void FyreTabSession::handleHostFontFace(const FontFacePayload& fontFace) {
    if (m_fontRegistry != nullptr) {
        (void)m_fontRegistry->registerFromPayload(fontFace);
    }
}

void FyreTabSession::rebuildPendingDialogsVariant() {
    m_pendingDialogs.clear();
    m_pendingDialogs.reserve(static_cast<qsizetype>(m_pendingDialogQueue.size()));
    for (const DialogRequest& req : m_pendingDialogQueue) {
        const QString kindStr = dialogKindToWireString(req.kind);
        QString defaultTitle = QStringLiteral("Notice");
        if (req.kind == DialogKind::Confirm) defaultTitle = QStringLiteral("Confirm");
        else if (req.kind == DialogKind::Prompt) defaultTitle = QStringLiteral("Input Required");

        m_pendingDialogs.append(QVariantMap{
            {QStringLiteral("active"), true},
            {QStringLiteral("requestId"), nodeIdToString(req.id)},
            {QStringLiteral("kind"), kindStr},
            {QStringLiteral("title"), defaultTitle},
            {QStringLiteral("message"), toQString(req.message)},
            {QStringLiteral("defaultText"), toQString(req.defaultText)},
            {QStringLiteral("confirmLabel"), QStringLiteral("OK")},
            {QStringLiteral("cancelLabel"), QStringLiteral("Cancel")},
        });
    }

    if (m_pendingDialogs.isEmpty()) {
        m_activeDialog = QVariantMap{{QStringLiteral("active"), false}};
    } else {
        m_activeDialog = m_pendingDialogs.first().toMap();
    }
    emit activeDialogChanged();
}

// ============================================================================
// FyreEngine
// ============================================================================

FyreEngine::FyreEngine(
    FyreEngineHost* externalHost,
    FyreElementRegistry* elementRegistry,
    QObject* parent)
    : QObject(parent)
    , m_eventQueue(std::make_shared<HostEventQueue>())
    , m_bridgeDelegate(std::make_unique<BridgeEventDelegate>(this))
    , m_lifecycleStore(
          defaultLifecycleCachePath(),
          [](std::string_view code, std::string_view msg) {
              FyreDiagnostics::shared().emitDiagnostic(
                  DiagnosticSeverity::Warning, toQString(code), toQString(msg));
          })
    , m_elementRegistry(elementRegistry != nullptr ? elementRegistry : &FyreElementRegistry::shared())
    , m_imageLoader(&FyreImageLoader::shared())
    , m_networkMonitor(new FyreNetworkMonitor(this))
    , m_environmentMonitor(new FyreEnvironmentMonitor(this, this))
    , m_windowCoordinator(new FyreWindowCoordinator(this, this))
    , m_deepLinkRouter(new FyreDeepLinkRouter(this, this))
    , m_profile(defaultQtProfile()) {
    initFyreQtResources();

    if (externalHost != nullptr) {
        m_host = externalHost;
    } else {
        m_ownedHost = std::make_unique<LocalVmlMockHost>("qt");
        m_host = m_ownedHost.get();
    }
    m_theme = m_profile.omarchyTheme;

    registerDefaultCapabilities();
    wireHostHooks();

    QPointer<FyreEngine> self(this);
    m_registryListenerToken = m_elementRegistry->addChangeListener([self]() {
        if (self) {
            self->syncDialectManifest();
        }
    });

    connect(m_networkMonitor, &FyreNetworkMonitor::reachabilityChanged, this,
        [this](const ReachabilityState& state) {
            if (m_host != nullptr) {
                m_host->setNetworkReachability(state);
            }
            for (FyreTabSession* s : std::as_const(m_sessions)) {
                if (s != nullptr) {
                    s->setNetworkOffline(!state.isConnected);
                }
            }
        });

    connect(m_networkMonitor, &FyreNetworkMonitor::reconnected, this, [this]() {
        if (!m_autoReloadOnReconnect || m_host == nullptr) {
            return;
        }
        for (FyreTabSession* s : std::as_const(m_sessions)) {
            if (s != nullptr) {
                s->reload();
            }
        }
    });

    start();
}

FyreEngine::~FyreEngine() {
    if (m_elementRegistry != nullptr && m_registryListenerToken != 0) {
        m_elementRegistry->removeChangeListener(m_registryListenerToken);
        m_registryListenerToken = 0;
    }
    shutdown();
}

void FyreEngine::enqueueHostEvent(HostEvent event) {
    if (!m_eventQueue) {
        return;
    }
    (void)m_eventQueue->push(std::move(event));
    if (QThread::currentThread() == this->thread()) {
        drainHostEvents();
    } else {
        QMetaObject::invokeMethod(this, &FyreEngine::drainHostEvents, Qt::QueuedConnection);
    }
}

void FyreEngine::drainHostEvents() {
    if (m_drainingQueue || !m_eventQueue) {
        return;
    }
    m_drainingQueue = true;
    while (true) {
        auto batch = m_eventQueue->drain();
        if (batch.empty()) {
            break;
        }
        for (const auto& ev : batch) {
            dispatchHostEventOnUiThread(ev);
        }
    }
    m_drainingQueue = false;
}

void FyreEngine::dispatchHostEventOnUiThread(const HostEvent& ev) {
    switch (ev.kind) {
    case HostEventKind::RenderCommit: {
        const auto& commit = std::get<RenderCommit>(ev.payload);
        if (FyreTabSession* sess = m_sessions.value(commit.tabId, nullptr)) {
            sess->applyCommit(commit);
        }
        break;
    }
    case HostEventKind::Navigation: {
        const auto& nav = std::get<NavigationEvent>(ev.payload);
        if (FyreTabSession* sess = m_sessions.value(nav.tabId, nullptr)) {
            sess->handleHostNavigation(nav);
        }
        break;
    }
    case HostEventKind::DialogRequest: {
        const auto& req = std::get<DialogRequest>(ev.payload);
        FyreTabSession* target = m_sessions.value(req.tabId, nullptr);
        if (target == nullptr) {
            target = m_activeSession.data();
        }
        if (target != nullptr) {
            target->handleHostDialogRequest(req);
        }
        break;
    }
    case HostEventKind::Console: {
        const auto& msg = std::get<ConsoleMessage>(ev.payload);
        DiagnosticSeverity sev = DiagnosticSeverity::Info;
        if (msg.level == ConsoleLevel::Warning) sev = DiagnosticSeverity::Warning;
        else if (msg.level == ConsoleLevel::Error) sev = DiagnosticSeverity::Error;
        FyreDiagnostics::shared().emitDiagnostic(
            sev, DiagnosticCodes::kConsoleMessage, toQString(msg.message));
        break;
    }
    case HostEventKind::NavigationFailure: {
        const auto& fail = std::get<NavigationFailure>(ev.payload);
        FyreTabSession* target = m_sessions.value(fail.tabId, nullptr);
        if (target == nullptr) {
            target = m_activeSession.data();
        }
        if (target != nullptr) {
            target->handleHostNavigationFailure(fail);
        }
        break;
    }
    case HostEventKind::ConnectionState: {
        const auto& cs = std::get<ConnectionState>(ev.payload);
        if (ev.tabId != kInvalidTabId) {
            if (FyreTabSession* sess = m_sessions.value(ev.tabId, nullptr)) {
                sess->handleHostConnectionState(cs);
            }
        } else {
            for (FyreTabSession* sess : std::as_const(m_sessions)) {
                if (sess != nullptr) {
                    sess->handleHostConnectionState(cs);
                }
            }
        }
        break;
    }
    case HostEventKind::FontFace: {
        const auto& ff = std::get<FontFacePayload>(ev.payload);
        if (ev.tabId != kInvalidTabId) {
            if (FyreTabSession* sess = m_sessions.value(ev.tabId, nullptr)) {
                sess->handleHostFontFace(ff);
                break;
            }
        }
        (void)m_fontRegistry.registerFromPayload(ff);
        break;
    }
    }
}

void FyreEngine::registerDefaultCapabilities() {
    (void)m_capabilities.registerCapability(std::make_shared<QtClipboardCapability>());
    (void)m_capabilities.registerCapability(std::make_shared<QtFilePickerCapability>());
    (void)m_capabilities.registerCapability(std::make_shared<QtShareCapability>());
}

void FyreEngine::wireHostHooks() {
    if (m_host == nullptr) {
        return;
    }
    m_host->setDelegate(m_bridgeDelegate.get());
    for (const QString& capId : m_capabilities.capabilityIds()) {
        m_host->registerCapabilityId(toStdString(capId));
    }
    QPointer<FyreEngine> self(this);
    m_host->setCapabilityHook(
        [self](std::string_view capId, std::string_view method, std::string_view payloadJson) -> std::string {
            if (!self) {
                return {};
            }
            return toStdString(self->m_capabilities.invokeJson(
                toQString(capId), toQString(method), toQString(payloadJson)));
        });
    m_host->setNativeFunctionHook(
        [self](TabId tabId, NodeId nodeId, std::string_view fnName, std::string_view argJson) -> std::string {
            if (!self || self->m_elementRegistry == nullptr) {
                return {};
            }
            return toStdString(self->m_elementRegistry->invokeFunction(
                tabId, nodeId, toQString(fnName), toQString(argJson)));
        });
}

bool FyreEngine::start() {
    if (m_started && !m_shutdown) {
        return true;
    }
    if (m_host == nullptr) {
        return false;
    }
    m_eventQueue->reopen();
    if (m_host->start() != Status::Ok) {
        return false;
    }
    m_started = true;
    m_shutdown = false;
    wireHostHooks();
    m_host->setClientProfile(m_profile.toBridgeProfile());
    syncDialectManifest();
    m_networkMonitor->startMonitoring();
    return true;
}

void FyreEngine::shutdown() {
    if (m_shutdown) {
        return;
    }
    m_shutdown = true;
    m_started = false;

    if (m_host != nullptr) {
        m_host->setDelegate(nullptr);
        m_host->setCapabilityHook(nullptr);
        m_host->setNativeFunctionHook(nullptr);
    }

    const QVector<TabId> tabIds = openTabIds();
    for (TabId tid : tabIds) {
        if (FyreTabSession* s = m_sessions.take(tid)) {
            delete s;
        }
        if (m_host != nullptr) {
            m_host->closeTab(tid);
        }
    }
    m_sessions.clear();
    if (m_activeSession != nullptr) {
        m_activeSession = nullptr;
        emit activeSessionChanged();
    }
    emit tabsChanged();

    m_eventQueue->close();

    if (m_host != nullptr) {
        m_host->flushStorage();
        m_host->shutdown();
    }
}

CraneMockHost* FyreEngine::craneMockHost() const {
    return dynamic_cast<CraneMockHost*>(m_host);
}

LocalVmlMockHost* FyreEngine::localMockHost() const {
    return dynamic_cast<LocalVmlMockHost*>(m_host);
}

size_t FyreEngine::ingestLifecycleVml(const QString& originUrl, const QString& rawVml) {
    return m_lifecycleStore.ingestRemoteVml(toStdString(originUrl), toStdString(rawVml));
}

QVector<TabId> FyreEngine::openTabIds() const {
    QVector<TabId> ids = m_sessions.keys().toVector();
    std::sort(ids.begin(), ids.end());
    return ids;
}

FyreTabSession* FyreEngine::openTab(const QString& initialUrl) {
    if (m_host == nullptr) {
        return nullptr;
    }
    if (!m_started && !m_shutdown) {
        start();
    }

    TabId tabId = kInvalidTabId;
    if (m_host->createTab("", tabId) != Status::Ok || tabId == kInvalidTabId) {
        return nullptr;
    }

    auto* sess = new FyreTabSession(
        m_host, tabId, &m_fontRegistry, &m_lifecycleStore, m_elementRegistry, m_imageLoader.data(), this);
    sess->setEnvironmentMonitor(m_environmentMonitor);
    sess->setReducedMotion(m_profile.reducedMotion);
    sess->setNetworkOffline(!m_networkMonitor->isConnected());
    for (FyreTabSession* existing : std::as_const(m_sessions)) {
        if (existing != nullptr) {
            existing->setActiveTabFlag(false);
        }
    }
    sess->setActiveTabFlag(true);
    m_sessions.insert(tabId, sess);
    m_activeSession = sess;

    // Push initial physical CSSEnv on tab creation
    if (m_environmentMonitor != nullptr) {
        m_host->setCssEnv(tabId, m_environmentMonitor->cssEnv());
    }

    emit activeSessionChanged();
    emit tabsChanged();

    if (!initialUrl.isEmpty()) {
        sess->navigate(initialUrl);
    }
    return sess;
}

FyreTabSession* FyreEngine::createSession(const QString& initialPath) {
    return openTab(initialPath);
}

bool FyreEngine::closeTab(const QString& tabId) {
    bool ok = false;
    const TabId tid = parseTabIdString(tabId, &ok);
    return ok && closeTab(tid);
}

FyreTabSession* FyreEngine::session(const QString& tabId) const {
    bool ok = false;
    const TabId tid = parseTabIdString(tabId, &ok);
    return ok ? session(tid) : nullptr;
}

bool FyreEngine::setActiveTab(const QString& tabId) {
    bool ok = false;
    const TabId tid = parseTabIdString(tabId, &ok);
    return ok && setActiveTab(tid);
}

bool FyreEngine::closeTab(TabId tabId) {
    const auto it = m_sessions.find(tabId);
    if (it == m_sessions.end()) {
        return false;
    }
    FyreTabSession* victim = it.value();
    m_sessions.erase(it);

    const bool wasActive = (m_activeSession == victim);
    delete victim;

    if (m_host != nullptr) {
        m_host->closeTab(tabId);
    }

    if (wasActive) {
        const auto remaining = openTabIds();
        m_activeSession = remaining.isEmpty() ? nullptr : m_sessions.value(remaining.last(), nullptr);
        if (m_activeSession != nullptr) {
            m_activeSession->setActiveTabFlag(true);
        }
        emit activeSessionChanged();
    }
    emit tabsChanged();
    return true;
}

FyreTabSession* FyreEngine::session(TabId tabId) const {
    return m_sessions.value(tabId, nullptr);
}

bool FyreEngine::setActiveTab(TabId tabId) {
    FyreTabSession* target = session(tabId);
    if (target == nullptr) {
        return false;
    }
    if (m_activeSession != target) {
        if (m_activeSession != nullptr) {
            m_activeSession->setActiveTabFlag(false);
        }
        m_activeSession = target;
        m_activeSession->setActiveTabFlag(true);
        emit activeSessionChanged();
    }
    return true;
}

void FyreEngine::setTheme(const QString& themeId) {
    const OmarchyTheme nextTheme = omarchyThemeFromString(themeId);
    m_hasExplicitThemeOverride = true;
    const bool themeDidChange = (m_theme != nextTheme);
    m_theme = nextTheme;

    const QString nextScheme = (m_theme == OmarchyTheme::SystemLight)
        ? QStringLiteral("light")
        : QStringLiteral("dark");
    const bool profileDidChange = (m_profile.omarchyTheme != m_theme || m_profile.colorScheme != nextScheme);
    m_profile.omarchyTheme = m_theme;
    m_profile.colorScheme = nextScheme;

    if (m_host != nullptr && (profileDidChange || themeDidChange)) {
        m_host->setClientProfile(m_profile.toBridgeProfile());
        fyre::bridge::UserPreferences prefs;
        prefs.colorScheme = (m_profile.colorScheme == QLatin1StringView("light"))
            ? ColorScheme::Light
            : ColorScheme::Dark;
        prefs.reducedMotion = m_profile.reducedMotion;
        prefs.highContrast = m_profile.highContrast;
        m_host->setPreferences(prefs);
    }

    if (themeDidChange) {
        emit themeChanged();
    }
    if (profileDidChange || themeDidChange) {
        emit profileChanged();
    }
}

void FyreEngine::setClientProfile(const QtClientProfile& profile) {
    const bool themeDidChange = (m_theme != profile.omarchyTheme);
    const QString prevAccept = m_profile.toAcceptHeader();
    m_profile = profile;
    if (m_profile.colorScheme.trimmed().toLower() != QLatin1StringView("light")) {
        m_profile.colorScheme = QStringLiteral("dark");
    } else {
        m_profile.colorScheme = QStringLiteral("light");
    }
    m_theme = m_profile.omarchyTheme;
    const bool profileDidChange = (prevAccept != m_profile.toAcceptHeader());

    if (m_host != nullptr) {
        m_host->setClientProfile(m_profile.toBridgeProfile());
    }
    for (FyreTabSession* s : std::as_const(m_sessions)) {
        if (s != nullptr) {
            s->setReducedMotion(m_profile.reducedMotion);
        }
    }
    if (themeDidChange) {
        emit themeChanged();
    }
    if (profileDidChange || themeDidChange) {
        emit profileChanged();
    }
}

bool FyreEngine::registerCapability(std::shared_ptr<FyreCapabilityProvider> provider) {
    if (!provider) {
        return false;
    }
    const QString capId = provider->capabilityId();
    if (!m_capabilities.registerCapability(std::move(provider))) {
        return false;
    }
    if (m_host != nullptr) {
        m_host->registerCapabilityId(toStdString(capId));
    }
    syncDialectManifest();
    return true;
}

bool FyreEngine::unregisterCapability(const QString& capabilityId) {
    if (!m_capabilities.unregisterCapability(capabilityId)) {
        return false;
    }
    if (m_host != nullptr) {
        m_host->unregisterCapabilityId(toStdString(capabilityId));
    }
    syncDialectManifest();
    return true;
}

QStringList FyreEngine::registeredCapabilityIds() const {
    return m_capabilities.capabilityIds();
}

bool FyreEngine::syncDialectManifest() {
    if (m_host == nullptr || m_elementRegistry == nullptr) {
        return false;
    }
    m_host->setDialectCapabilities(
        m_elementRegistry->makeDialectCapabilities(),
        [](std::string_view stmt) {
            return FyreQtStyleParser::probeModifierSignature(toQString(stmt));
        });
    return m_host->registerDialectManifest(currentDialectManifest()) == Status::Ok;
}

DialectManifest FyreEngine::currentDialectManifest() const {
    if (m_elementRegistry == nullptr) {
        return {};
    }
    return m_elementRegistry->makeDialectManifest(m_capabilities.capabilityIds());
}

QString FyreEngine::currentDialectManifestJson() const {
    const auto manifest = currentDialectManifest();
    fyre::bridge::WireEncoder enc;
    enc.writeDialectManifest(manifest);
    const auto jsonOpt = fyre::bridge::wireToJson(fyre::bridge::WireJsonKind::DialectManifest, enc.span());
    return jsonOpt.has_value() ? toQString(*jsonOpt) : QString{};
}

std::optional<DevToolsInfo> FyreEngine::startDevTools(const DevToolsOptions& options) {
    if (m_host == nullptr) {
        return std::nullopt;
    }
    DevToolsInfo info;
    if (m_host->startDevTools(options, info) != Status::Ok) {
        FyreDiagnostics::shared().emitDiagnostic(
            DiagnosticSeverity::Warning,
            DiagnosticCodes::kDevToolsUnavailable,
            QStringLiteral("Failed to start DevTools server on %1:%2.").arg(toQString(options.host)).arg(options.port));
        return std::nullopt;
    }
    return info;
}

void FyreEngine::stopDevTools() {
    if (m_host != nullptr) {
        m_host->stopDevTools();
    }
}

std::optional<DevToolsInfo> FyreEngine::devToolsInfo() const {
    if (auto* mock = craneMockHost()) {
        return mock->queryDevToolsInfo();
    }
    return std::nullopt;
}

void FyreEngine::setAutoReloadOnReconnect(bool enabled) {
    if (m_autoReloadOnReconnect != enabled) {
        m_autoReloadOnReconnect = enabled;
        emit autoReloadOnReconnectChanged();
    }
}

void FyreEngine::handleMemoryPressure(MemoryPressureLevel level) {
    const bool aggressive = (level == MemoryPressureLevel::Critical);
    for (FyreTabSession* s : std::as_const(m_sessions)) {
        if (s != nullptr) {
            s->shrinkForMemoryPressure(aggressive);
        }
    }
    if (m_imageLoader != nullptr) {
        m_imageLoader->shrinkIfNeeded(aggressive);
    }
    if (aggressive) {
        FyreQtStyleParser::clearCache();
    }
    if (m_host != nullptr) {
        m_host->notifyMemoryPressure(static_cast<uint8_t>(level));
    }
    emit memoryPressureHandled(static_cast<int>(level));
}

void FyreEngine::triggerMemoryPressure(const QString& level) {
    const QString low = level.trimmed().toLower();
    if (low == QLatin1StringView("critical")) {
        handleMemoryPressure(MemoryPressureLevel::Critical);
    } else {
        handleMemoryPressure(MemoryPressureLevel::Warning);
    }
}

void FyreEngine::flushStorage() {
    if (m_host != nullptr) {
        m_host->flushStorage();
    }
}

FyreRestorableSessionState FyreEngine::captureSessionState() const {
    FyreRestorableSessionState state;
    state.schemaVersion = FyreRestorableSessionState::kSchemaVersion;
    state.themeId = themeId();

    const QVector<TabId> ids = openTabIds();
    int idx = 0;
    for (TabId tid : ids) {
        FyreTabSession* s = m_sessions.value(tid, nullptr);
        if (s == nullptr) {
            continue;
        }
        if (s == m_activeSession) {
            state.activeTabIndex = idx;
        }
        FyreRestorableTabState ts;
        ts.currentUrl = s->currentUrl();
        ts.history = s->historyEntries();
        ts.historyIndex = s->historyIndex();
        state.tabs.append(std::move(ts));
        ++idx;
    }
    return state;
}

bool FyreEngine::restoreSessionState(const FyreRestorableSessionState& state) {
    if (state.schemaVersion != FyreRestorableSessionState::kSchemaVersion || m_host == nullptr) {
        return false;
    }
    setTheme(state.themeId);

    const QVector<TabId> existing = openTabIds();
    for (TabId tid : existing) {
        closeTab(tid);
    }

    QVector<TabId> restoredIds;
    for (const auto& ts : state.tabs) {
        const QString url = !ts.currentUrl.isEmpty()
            ? ts.currentUrl
            : (!ts.history.isEmpty() ? ts.history.last() : QString{});
        if (FyreTabSession* s = openTab(url)) {
            restoredIds.append(s->rawTabId());
        }
    }

    if (!restoredIds.isEmpty()) {
        const int targetIdx = std::clamp(state.activeTabIndex, 0, static_cast<int>(restoredIds.size()) - 1);
        setActiveTab(restoredIds[targetIdx]);
    }
    return true;
}

std::optional<QByteArray> FyreEngine::serializeSessionState() const {
    return captureSessionState().toJson();
}

bool FyreEngine::restoreSessionStateJson(const QByteArray& json) {
    const auto parsed = FyreRestorableSessionState::fromJson(json);
    if (!parsed.has_value()) {
        return false;
    }
    return restoreSessionState(*parsed);
}

#ifdef FYRE_ENABLE_DEBUG_TOOLS
void FyreEngine::setDiagnosticsHudVisible(bool visible) {
    if (m_diagnosticsHudVisible != visible) {
        m_diagnosticsHudVisible = visible;
        emit diagnosticsOverlayChanged();
    }
}

void FyreEngine::setHighlightedNode(const QString& nodeId) {
    bool ok = false;
    const NodeId nid = parseNodeIdString(nodeId, &ok);
    setHighlightedNode(ok ? nid : kInvalidNodeId);
}

void FyreEngine::setHighlightedNode(NodeId nodeId) {
    if (m_highlightedNodeId != nodeId) {
        m_highlightedNodeId = nodeId;
        emit diagnosticsOverlayChanged();
    }
}

void FyreEngine::clearHighlightedNode() {
    setHighlightedNode(kInvalidNodeId);
}

QVariantMap FyreEngine::diagnosticsOverlaySnapshot() const {
    QVariantMap out;
    out.insert(QStringLiteral("visible"), m_diagnosticsHudVisible);
    out.insert(QStringLiteral("highlightedNodeId"), nodeIdToString(m_highlightedNodeId));
    out.insert(QStringLiteral("tabCount"), tabCount());
    out.insert(QStringLiteral("styleCacheEntries"), static_cast<int>(FyreQtStyleParser::cacheSize()));
    out.insert(QStringLiteral("styleCacheHits"), static_cast<qulonglong>(FyreQtStyleParser::cacheHits()));
    out.insert(QStringLiteral("styleCacheMisses"), static_cast<qulonglong>(FyreQtStyleParser::cacheMisses()));
    out.insert(QStringLiteral("imageCacheEntries"),
        m_imageLoader != nullptr ? static_cast<int>(m_imageLoader->entryCount()) : 0);
    out.insert(QStringLiteral("diagnosticsEmitted"),
        static_cast<qulonglong>(FyreDiagnostics::shared().totalEmittedCount()));
    out.insert(QStringLiteral("diagnosticsSuppressed"),
        static_cast<qulonglong>(FyreDiagnostics::shared().totalSuppressedCount()));
    out.insert(QStringLiteral("recentDiagnostics"), FyreDiagnostics::shared().recentDiagnosticsVariant());
    if (m_activeSession != nullptr) {
        out.insert(QStringLiteral("activeNodeCount"), m_activeSession->nodeCount());
        out.insert(QStringLiteral("activeLastCommitMs"), m_activeSession->lastCommitMs());
        out.insert(QStringLiteral("activeRevision"), m_activeSession->revision());
    }
    return out;
}
#endif

void FyreEngine::registerQmlImageProvider(QQmlEngine* qmlEngine, FyreImageLoader* imageLoader) {
    if (qmlEngine == nullptr) {
        return;
    }
    initFyreQtResources();
    if (qmlEngine->imageProvider(QStringLiteral("fyre")) == nullptr) {
        qmlEngine->addImageProvider(QStringLiteral("fyre"), new FyreProceduralImageProvider());
    }
    if (qmlEngine->imageProvider(QStringLiteral("fyre-async")) == nullptr) {
        qmlEngine->addImageProvider(
            QStringLiteral("fyre-async"),
            new FyreAsyncImageProvider(imageLoader != nullptr ? imageLoader : &FyreImageLoader::shared()));
    }
}

} // namespace fyre::qt
