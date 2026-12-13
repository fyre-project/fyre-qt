#include "fyre/bridge/mock_host.h"

#include "crane_wire_codec.h"

#include <QJsonDocument>
#include <QJsonObject>
#include <QMutexLocker>

#include <algorithm>
#include <cstring>

namespace fyre::bridge {

struct CraneEventTrampoline {
    static void onEvent(
        void* ctx,
        uint32_t kind,
        crane_tab_id tabId,
        crane_bytes_t payload) {
        if (ctx == nullptr) {
            return;
        }
        static_cast<LocalVmlMockHost*>(ctx)->onCraneEvent(
            kind,
            static_cast<TabId>(tabId),
            payload.ptr,
            payload.len);
    }

    static crane_owned_bytes_t onCapabilityInvoke(
        void* ctx,
        crane_bytes_t capabilityId,
        crane_bytes_t method,
        crane_bytes_t payloadJson) {
        if (ctx == nullptr) {
            return {nullptr, 0};
        }
        const QString result = static_cast<LocalVmlMockHost*>(ctx)->onCapabilityInvoke(
            detail::fromCraneBytes(capabilityId),
            detail::fromCraneBytes(method),
            detail::fromCraneBytes(payloadJson));
        if (result.isEmpty()) {
            return {nullptr, 0};
        }
        const QByteArray utf8 = result.toUtf8();
        crane_owned_bytes_t out = crane_alloc_bytes(static_cast<size_t>(utf8.size()));
        if (out.ptr != nullptr && !utf8.isEmpty()) {
            std::memcpy(out.ptr, utf8.constData(), static_cast<size_t>(utf8.size()));
        }
        return out;
    }

    static crane_owned_bytes_t onNativeFunctionInvoke(
        void* ctx,
        crane_tab_id tabId,
        crane_node_id nodeId,
        crane_bytes_t fnName,
        crane_bytes_t argJson) {
        if (ctx == nullptr) {
            return {nullptr, 0};
        }
        const QString result = static_cast<LocalVmlMockHost*>(ctx)->onNativeFunctionInvoke(
            static_cast<TabId>(tabId),
            static_cast<NodeId>(nodeId),
            detail::fromCraneBytes(fnName),
            detail::fromCraneBytes(argJson));
        if (result.isEmpty()) {
            return {nullptr, 0};
        }
        const QByteArray utf8 = result.toUtf8();
        crane_owned_bytes_t out = crane_alloc_bytes(static_cast<size_t>(utf8.size()));
        if (out.ptr != nullptr && !utf8.isEmpty()) {
            std::memcpy(out.ptr, utf8.constData(), static_cast<size_t>(utf8.size()));
        }
        return out;
    }
};

struct LocalVmlMockHost::CapturedEvents {
    QVector<detail::WireRenderCommit> commits;
    QVector<FontFaceDescriptor> fontFaces;
    QVector<Diagnostic> diagnostics;
};

class LocalVmlMockHost::CaptureGuard {
public:
    CaptureGuard(CapturedEvents*& slot, CapturedEvents& target)
        : m_slot(slot)
        , m_prev(slot) {
        m_slot = &target;
    }

    ~CaptureGuard() { m_slot = m_prev; }

    CaptureGuard(const CaptureGuard&) = delete;
    CaptureGuard& operator=(const CaptureGuard&) = delete;

private:
    CapturedEvents*& m_slot;
    CapturedEvents* m_prev = nullptr;
};

namespace {

bool nodeContainsId(const SubtreeNode& node, NodeId targetId) {
    return node.findById(targetId) != nullptr;
}

std::optional<SubtreeNode> extractNodeById(SubtreeNode& current, NodeId targetId) {
    for (qsizetype i = 0; i < current.children.size(); ++i) {
        if (current.children[i].id == targetId) {
            SubtreeNode extracted = std::move(current.children[i]);
            current.children.removeAt(i);
            return extracted;
        }
        if (auto nested = extractNodeById(current.children[i], targetId); nested.has_value()) {
            return nested;
        }
    }
    return std::nullopt;
}

bool removeNodeById(SubtreeNode& current, NodeId targetId) {
    return extractNodeById(current, targetId).has_value();
}

SubtreeNode* findMutableNode(
    std::optional<SubtreeNode>& root,
    QHash<NodeId, SubtreeNode>& detached,
    NodeId targetId) {
    if (root.has_value()) {
        if (SubtreeNode* found = root->findById(targetId)) {
            return found;
        }
    }
    if (const auto it = detached.find(targetId); it != detached.end()) {
        return &it.value();
    }
    return nullptr;
}

bool existsAnywhere(
    const std::optional<SubtreeNode>& root,
    const QHash<NodeId, SubtreeNode>& detached,
    NodeId targetId) {
    if (root.has_value() && root->findById(targetId) != nullptr) {
        return true;
    }
    for (auto it = detached.cbegin(); it != detached.cend(); ++it) {
        if (it.value().findById(targetId) != nullptr) {
            return true;
        }
    }
    return false;
}

void collectPreOrderElements(const SubtreeNode& node, QVector<const SubtreeNode*>& out) {
    if (node.kind == NodeKind::Element) {
        out.append(&node);
    }
    for (const auto& child : node.children) {
        collectPreOrderElements(child, out);
    }
}

QVector<FontFaceDescriptor> mergeFontFaces(
    const QVector<FontFaceDescriptor>& headFaces,
    const QVector<FontFaceDescriptor>& vssFaces) {
    QVector<FontFaceDescriptor> merged = headFaces;
    for (const auto& ff : vssFaces) {
        if (!merged.contains(ff)) {
            merged.append(ff);
        }
    }
    return merged;
}

void internStyleOpsFromMap(
    const SubtreeNode& root,
    const QHash<NodeId, QStringList>& nextStyles,
    const QHash<NodeId, QStringList>* prevStyles,
    QStringList& outStyleTable,
    QVector<RenderOp>& outStyleOps) {
    QVector<const SubtreeNode*> elements;
    collectPreOrderElements(root, elements);

    QHash<QString, quint32> internTable;
    for (qsizetype i = 0; i < outStyleTable.size(); ++i) {
        internTable.insert(outStyleTable[i], static_cast<quint32>(i));
    }
    auto internMod = [&](const QString& mod) -> quint32 {
        if (const auto it = internTable.constFind(mod); it != internTable.cend()) {
            return it.value();
        }
        const auto id = static_cast<quint32>(outStyleTable.size());
        outStyleTable.append(mod);
        internTable.insert(mod, id);
        return id;
    };

    for (const SubtreeNode* elem : elements) {
        const QStringList newMods = nextStyles.value(elem->id);
        if (prevStyles != nullptr) {
            const QStringList oldMods = prevStyles->value(elem->id);
            if (newMods == oldMods) {
                continue;
            }
            if (newMods.isEmpty()) {
                outStyleOps.append(RenderOp::clearStyles(elem->id));
                continue;
            }
        } else if (newMods.isEmpty()) {
            continue;
        }

        QVector<quint32> ids;
        ids.reserve(newMods.size());
        for (const QString& mod : newMods) {
            ids.append(internMod(mod));
        }
        outStyleOps.append(RenderOp::setInternedStyles(elem->id, std::move(ids)));
    }
}

void applyCapturedStyleCommits(
    TabId tabId,
    const QVector<detail::WireRenderCommit>& commits,
    QHash<NodeId, QStringList>& inOutStyles) {
    for (const auto& wireCommit : commits) {
        if (static_cast<TabId>(wireCommit.tabId) != tabId) {
            continue;
        }
        for (const auto& op : wireCommit.ops) {
            if (op.tag == detail::WireRenderOp::Tag::SetInternedStyles) {
                QStringList resolved;
                resolved.reserve(op.styleIndices.size());
                for (uint32_t idx : op.styleIndices) {
                    if (static_cast<qsizetype>(idx) < wireCommit.styleTable.size()) {
                        resolved.append(wireCommit.styleTable[static_cast<qsizetype>(idx)]);
                    }
                }
                inOutStyles.insert(static_cast<NodeId>(op.nodeId), std::move(resolved));
            } else if (op.tag == detail::WireRenderOp::Tag::SetResolvedStyles) {
                if (op.styleStatements.has_value()) {
                    inOutStyles.insert(static_cast<NodeId>(op.nodeId), *op.styleStatements);
                } else {
                    inOutStyles.insert(static_cast<NodeId>(op.nodeId), {});
                }
            }
        }
    }
}

void normalizeWireInlineStyles(detail::WireSubtreeNode& node) {
    for (auto& kv : node.attributes) {
        if (kv.key == QLatin1StringView("style")
            && kv.value.contains(QLatin1StringView("attr("), Qt::CaseInsensitive)) {
            kv.value = detail::normalizeUntypedVssAttrCalls(kv.value);
        }
    }
    for (auto& child : node.children) {
        normalizeWireInlineStyles(child);
    }
}

} // namespace

MockRouteResponse MockRouteResponse::ok(QString vmlBody, QString contentType, bool cacheable) {
    MockRouteResponse r;
    r.statusCode = 200;
    r.contentType = std::move(contentType);
    r.body = std::move(vmlBody);
    r.cacheable = cacheable;
    return r;
}

MockRouteResponse MockRouteResponse::notFound(QString body) {
    MockRouteResponse r;
    r.statusCode = 404;
    r.contentType = QString(kVmlMediaType);
    r.body = std::move(body);
    r.cacheable = false;
    return r;
}

MockRouteResponse MockRouteResponse::serviceUnavailable(QString body) {
    MockRouteResponse r;
    r.statusCode = 503;
    r.contentType = QString(kVmlMediaType);
    r.body = std::move(body);
    r.cacheable = false;
    return r;
}

MockRouteResponse MockRouteResponse::error(int statusCode, QString body) {
    MockRouteResponse r;
    r.statusCode = statusCode;
    r.contentType = QString(kVmlMediaType);
    r.body = std::move(body);
    r.cacheable = false;
    return r;
}

LocalVmlMockHost::LocalVmlMockHost(ClientProfile initialProfile, QObject* parent)
    : FyreEngineHost(parent)
    , m_profile(std::move(initialProfile))
    , m_capabilities(DialectCapabilities::qtDefault()) {
    const QByteArray dialectUtf8 = QString(kDialectName).toUtf8();
    crane_mock_host_options_t opts{};
    opts.struct_size = sizeof(crane_mock_host_options_t);
    opts.mode = CRANE_HOST_MODE_LOCAL_VML;
    opts.dialect = detail::asCraneBytes(dialectUtf8);
    opts.on_event = &CraneEventTrampoline::onEvent;
    opts.event_ctx = this;

    m_craneHost = crane_mock_host_create(&opts);
    if (m_craneHost != nullptr) {
        if (crane_mock_host_start(m_craneHost) == CRANE_MOCK_OK) {
            m_started = true;
        }
        crane_mock_host_set_capability_hook(
            m_craneHost,
            &CraneEventTrampoline::onCapabilityInvoke,
            this,
            nullptr);
        crane_mock_host_set_native_function_hook(
            m_craneHost,
            &CraneEventTrampoline::onNativeFunctionInvoke,
            this,
            nullptr);
        pushCapabilitiesToCraneLocked();
        pushProfileToCraneLocked(m_profile, false);
    }
}

LocalVmlMockHost::~LocalVmlMockHost() {
    if (m_craneHost != nullptr) {
        crane_mock_host_set_capability_hook(m_craneHost, nullptr, nullptr, nullptr);
        crane_mock_host_set_native_function_hook(m_craneHost, nullptr, nullptr, nullptr);
        crane_mock_host_set_delegate(m_craneHost, nullptr, nullptr);
        crane_mock_host_shutdown(m_craneHost);
        crane_mock_host_destroy(m_craneHost);
        m_craneHost = nullptr;
    }
}

bool LocalVmlMockHost::start() {
    QMutexLocker locker(&m_mutex);
    if (m_craneHost == nullptr || m_shutdown) {
        return false;
    }
    if (m_started) {
        return true;
    }
    const bool ok = (crane_mock_host_start(m_craneHost) == CRANE_MOCK_OK);
    m_started = ok;
    return ok;
}

void LocalVmlMockHost::shutdown() {
    QMutexLocker locker(&m_mutex);
    if (m_shutdown) {
        return;
    }
    m_shutdown = true;
    m_started = false;
    if (m_craneHost != nullptr) {
        crane_mock_host_stop_devtools(m_craneHost);
        crane_mock_host_shutdown(m_craneHost);
    }
    m_tabs.clear();
    m_pendingDialogs.clear();
}

bool LocalVmlMockHost::isStarted() const {
    QMutexLocker locker(&m_mutex);
    return m_started && !m_shutdown;
}

bool LocalVmlMockHost::isShutdown() const {
    QMutexLocker locker(&m_mutex);
    return m_shutdown;
}

QString LocalVmlMockHost::onCapabilityInvoke(
    const QString& capId,
    const QString& method,
    const QString& payloadJson) {
    CapabilityInvokeHandler hookCopy;
    {
        QMutexLocker locker(&m_mutex);
        hookCopy = m_capabilityHook;
    }
    if (!hookCopy) {
        return {};
    }
    return hookCopy(capId, method, payloadJson);
}

QString LocalVmlMockHost::onNativeFunctionInvoke(
    TabId tabId,
    NodeId nodeId,
    const QString& fnName,
    const QString& argJson) {
    NativeFunctionHandler hookCopy;
    {
        QMutexLocker locker(&m_mutex);
        hookCopy = m_nativeFunctionHook;
    }
    if (!hookCopy) {
        return {};
    }
    return hookCopy(tabId, nodeId, fnName, argJson);
}

void LocalVmlMockHost::onCraneEvent(
    uint32_t kind,
    TabId /*tabId*/,
    const uint8_t* ptr,
    size_t len) {
    if (m_capture == nullptr || ptr == nullptr || len == 0) {
        return;
    }
    const crane_bytes_t slice{ptr, len};
    detail::WireDecoder dec(slice);

    if (kind == CRANE_EVENT_RENDER_COMMIT) {
        detail::WireRenderCommit commit;
        if (dec.readRenderCommit(commit)) {
            m_capture->commits.append(std::move(commit));
        }
    } else if (kind == CRANE_EVENT_FONT_FACE) {
        detail::WireFontFacePayload ff;
        if (dec.readFontFacePayload(ff)) {
            m_capture->fontFaces.append(detail::fromWireFontFace(ff));
        }
    } else if (kind == CRANE_EVENT_CONSOLE) {
        detail::WireConsoleMessage msg;
        if (dec.readConsoleMessage(msg)) {
            detail::WireDiagnostic wd;
            wd.severity = (msg.level >= 3u) ? 1u : 0u;
            wd.message = msg.message;
            m_capture->diagnostics.append(detail::mapCraneVssDiagnostic(wd));
        }
    }
}

void LocalVmlMockHost::pushCapabilitiesToCraneLocked() {
    if (m_craneHost == nullptr) {
        return;
    }
    detail::WireEncoder enc;
    enc.writeDialectCapabilities(detail::toWireDialectCapabilities(m_capabilities));
    crane_mock_host_set_dialect_capabilities(
        m_craneHost,
        enc.view(),
        &detail::craneSupportsProbeTrampoline,
        &m_capabilities,
        nullptr);
}

void LocalVmlMockHost::pushProfileToCraneLocked(const ClientProfile& profile, bool includeViewports) {
    if (m_craneHost == nullptr) {
        return;
    }
    {
        detail::WireEncoder prefsEnc;
        prefsEnc.writeUserPreferences(detail::toWireUserPreferences(profile));
        crane_mock_host_set_preferences(m_craneHost, prefsEnc.view());
    }
    if (includeViewports) {
        QVector<TabId> tabIds = m_tabs.keys().toVector();
        std::sort(tabIds.begin(), tabIds.end());
        const crane_viewport_metrics_t metrics{
            static_cast<double>(profile.width),
            static_cast<double>(profile.height),
            profile.scale,
            60.0,
        };
        for (TabId tabId : tabIds) {
            crane_mock_host_set_viewport(m_craneHost, tabId, metrics);
        }
    }
    {
        detail::WireEncoder profEnc;
        profEnc.writeClientProfile(detail::toWireClientProfile(profile));
        crane_mock_host_set_client_profile(m_craneHost, profEnc.view());
    }
}

void LocalVmlMockHost::registerRoute(const QString& path, RouteHandler handler) {
    QMutexLocker locker(&m_mutex);
    m_routes.insert(path, std::move(handler));
}

void LocalVmlMockHost::registerStaticRoute(
    const QString& path,
    const QString& vmlBody,
    int statusCode,
    bool cacheable) {
    registerRoute(path, [vmlBody, statusCode, cacheable](const ClientProfile&) {
        MockRouteResponse r;
        r.statusCode = statusCode;
        r.contentType = QString(kVmlMediaType);
        r.body = vmlBody;
        r.cacheable = cacheable;
        return r;
    });
    if (statusCode == 200 && m_craneHost != nullptr) {
        const QByteArray pathUtf8 = path.toUtf8();
        const QByteArray vmlUtf8 = detail::normalizeVmlInlineStyleAttrCalls(vmlBody).toUtf8();
        (void)crane_mock_host_register_route(
            m_craneHost,
            detail::asCraneBytes(pathUtf8),
            detail::asCraneBytes(vmlUtf8),
            false);
    }
}

void LocalVmlMockHost::unregisterRoute(const QString& path) {
    QMutexLocker locker(&m_mutex);
    m_routes.remove(path);
}

void LocalVmlMockHost::registerStylesheet(
    const QString& path,
    const QString& contentType,
    const QString& body) {
    QMutexLocker locker(&m_mutex);
    if (m_craneHost == nullptr) {
        return;
    }
    const QByteArray pathUtf8 = path.toUtf8();
    const QByteArray ctUtf8 = contentType.toUtf8();
    const QByteArray bodyUtf8 = detail::normalizeUntypedVssAttrCalls(body).toUtf8();
    (void)crane_mock_host_register_stylesheet(
        m_craneHost,
        detail::asCraneBytes(pathUtf8),
        detail::asCraneBytes(ctUtf8),
        detail::asCraneBytes(bodyUtf8),
        false);
    (void)crane_mock_host_register_stylesheet(
        m_craneHost,
        detail::asCraneBytes(pathUtf8),
        detail::asCraneBytes(ctUtf8),
        detail::asCraneBytes(bodyUtf8),
        true);
}

void LocalVmlMockHost::unregisterStylesheet(const QString& path) {
    QMutexLocker locker(&m_mutex);
    if (m_craneHost == nullptr) {
        return;
    }
    const QByteArray pathUtf8 = path.toUtf8();
    crane_mock_host_unregister_stylesheet(m_craneHost, detail::asCraneBytes(pathUtf8));
}

void LocalVmlMockHost::setSimulatedOffline(bool offline) {
    QMutexLocker locker(&m_mutex);
    if (m_craneHost != nullptr) {
        crane_mock_host_set_simulated_offline(m_craneHost, offline);
    }
    setConnectionStateLocked(offline ? ConnectionState::Disconnected : ConnectionState::Connected);
}

bool LocalVmlMockHost::isSimulatedOffline() const {
    QMutexLocker locker(&m_mutex);
    return m_craneHost != nullptr && crane_mock_host_is_simulated_offline(m_craneHost);
}

void LocalVmlMockHost::setSimulatedStatusOverride(const QString& path, int statusCode) {
    QMutexLocker locker(&m_mutex);
    m_statusOverrides.insert(path, statusCode);
}

void LocalVmlMockHost::clearSimulatedStatusOverride(const QString& path) {
    QMutexLocker locker(&m_mutex);
    m_statusOverrides.remove(path);
}

void LocalVmlMockHost::clearAllSimulatedStatusOverrides() {
    QMutexLocker locker(&m_mutex);
    m_statusOverrides.clear();
}

void LocalVmlMockHost::markCachedRoute(
    const QString& path,
    const QString& vmlBody,
    const QString& contentType) {
    QMutexLocker locker(&m_mutex);
    m_cache.insert(path, CachedEntry{contentType, vmlBody});
    if (m_craneHost != nullptr) {
        const QByteArray pathUtf8 = path.toUtf8();
        const QByteArray vmlUtf8 = detail::normalizeVmlInlineStyleAttrCalls(vmlBody).toUtf8();
        (void)crane_mock_host_register_route(
            m_craneHost,
            detail::asCraneBytes(pathUtf8),
            detail::asCraneBytes(vmlUtf8),
            true);
    }
}

bool LocalVmlMockHost::isRouteCached(const QString& path) const {
    QMutexLocker locker(&m_mutex);
    return m_cache.contains(path);
}

void LocalVmlMockHost::clearCache() {
    QMutexLocker locker(&m_mutex);
    m_cache.clear();
}

LifecycleTemplateStore& LocalVmlMockHost::lifecycleTemplates() {
    return m_lifecycleTemplates;
}

const LifecycleTemplateStore& LocalVmlMockHost::lifecycleTemplates() const {
    return m_lifecycleTemplates;
}

DialectCapabilities& LocalVmlMockHost::capabilities() {
    return m_capabilities;
}

const DialectCapabilities& LocalVmlMockHost::capabilities() const {
    return m_capabilities;
}

void LocalVmlMockHost::syncDialectCapabilities() {
    QMutexLocker locker(&m_mutex);
    pushCapabilitiesToCraneLocked();
}

void LocalVmlMockHost::setViewport(TabId tabId, const ViewportMetrics& metrics) {
    QMutexLocker locker(&m_mutex);
    m_geometry.updateViewport(metrics);
    if (m_craneHost == nullptr) {
        return;
    }
    const crane_viewport_metrics_t cMetrics{
        metrics.width,
        metrics.height,
        metrics.scaleFactor,
        metrics.refreshRateHz,
    };
    CapturedEvents captured;
    {
        CaptureGuard guard(m_capture, captured);
        crane_mock_host_set_viewport(m_craneHost, tabId, cMetrics);
    }
    if (auto it = m_tabs.find(tabId); it != m_tabs.end() && it->root.has_value()) {
        (void)commitCapturedStyleDiff(it.value(), captured, false);
    }
}

void LocalVmlMockHost::setCssEnv(TabId tabId, const CssEnv& env) {
    QMutexLocker locker(&m_mutex);
    if (m_craneHost == nullptr) {
        return;
    }
    detail::WireEncoder enc;
    enc.writeCssEnv(detail::toWireCssEnv(env));
    CapturedEvents discarded;
    CaptureGuard guard(m_capture, discarded);
    crane_mock_host_set_css_env(m_craneHost, tabId, enc.view());
}

void LocalVmlMockHost::setPreferences(const UserPreferences& prefs) {
    QMutexLocker locker(&m_mutex);
    if (m_craneHost == nullptr) {
        return;
    }
    detail::WireEncoder enc;
    enc.writeUserPreferences(detail::toWireUserPreferences(prefs));
    CapturedEvents captured;
    {
        CaptureGuard guard(m_capture, captured);
        crane_mock_host_set_preferences(m_craneHost, enc.view());
    }
    QVector<TabId> tabIds = m_tabs.keys().toVector();
    std::sort(tabIds.begin(), tabIds.end());
    for (TabId tid : tabIds) {
        if (auto it = m_tabs.find(tid); it != m_tabs.end() && it->root.has_value()) {
            (void)commitCapturedStyleDiff(it.value(), captured, false);
        }
    }
}

void LocalVmlMockHost::setVisibility(TabId tabId, bool visible) {
    QMutexLocker locker(&m_mutex);
    if (m_craneHost != nullptr) {
        crane_mock_host_set_visibility(m_craneHost, tabId, visible);
    }
}

void LocalVmlMockHost::setNetworkReachability(const ReachabilityState& state) {
    QMutexLocker locker(&m_mutex);
    m_recordedReachability.append(state);
    if (m_craneHost != nullptr) {
        detail::WireEncoder enc;
        enc.writeReachabilityState(detail::toWireReachabilityState(state));
        crane_mock_host_set_network_reachability(m_craneHost, enc.view());
    }
}

void LocalVmlMockHost::notifyLayoutUpdated(TabId tabId) {
    QMutexLocker locker(&m_mutex);
    if (m_craneHost != nullptr) {
        crane_mock_host_notify_layout_updated(m_craneHost, tabId);
    }
}

void LocalVmlMockHost::notifyMemoryPressure(MemoryPressureLevel level) {
    QMutexLocker locker(&m_mutex);
    m_recordedMemoryPressure.append(level);
    if (m_craneHost != nullptr) {
        crane_mock_host_notify_memory_pressure(m_craneHost, static_cast<uint8_t>(level));
    }
}

void LocalVmlMockHost::flushStorage() {
    QMutexLocker locker(&m_mutex);
    ++m_flushStorageCount;
    if (m_lifecycleTemplates.isDiskPersistenceEnabled()) {
        (void)m_lifecycleTemplates.flushToDisk();
    }
    if (m_craneHost != nullptr) {
        crane_mock_host_flush_storage(m_craneHost);
    }
}

bool LocalVmlMockHost::registerDialectManifest(const DialectManifest& manifest) {
    QMutexLocker locker(&m_mutex);
    if (m_craneHost == nullptr) {
        return false;
    }
    detail::WireEncoder enc;
    enc.writeDialectManifest(detail::toWireDialectManifest(manifest));
    return crane_mock_host_register_dialect_manifest(m_craneHost, enc.view()) == CRANE_MOCK_OK;
}

std::optional<DialectManifest> LocalVmlMockHost::queryDialectManifest() const {
    QMutexLocker locker(&m_mutex);
    if (m_craneHost == nullptr) {
        return std::nullopt;
    }
    detail::OwnedCraneBytes out;
    if (crane_mock_host_query(m_craneHost, CRANE_QUERY_DIALECT_MANIFEST, 0, out.outPtr()) != CRANE_MOCK_OK
        || out.empty()) {
        return std::nullopt;
    }
    detail::WireDecoder dec(out.view());
    detail::WireDialectManifest wire;
    if (!dec.readDialectManifest(wire)) {
        return std::nullopt;
    }
    return detail::fromWireDialectManifest(wire);
}

QString LocalVmlMockHost::dialectManifestToJson(const DialectManifest& manifest) const {
    detail::WireEncoder enc;
    enc.writeDialectManifest(detail::toWireDialectManifest(manifest));
    detail::OwnedCraneBytes outJson;
    if (crane_wire_to_json(CRANE_WIRE_KIND_DIALECT_MANIFEST, enc.view(), outJson.outPtr()) != CRANE_MOCK_OK) {
        return {};
    }
    return outJson.toQString();
}

void LocalVmlMockHost::registerCapabilityId(const QString& capabilityId) {
    QMutexLocker locker(&m_mutex);
    if (m_craneHost == nullptr) {
        return;
    }
    const QByteArray utf8 = capabilityId.toUtf8();
    crane_mock_host_register_capability_id(m_craneHost, detail::asCraneBytes(utf8));
}

void LocalVmlMockHost::unregisterCapabilityId(const QString& capabilityId) {
    QMutexLocker locker(&m_mutex);
    if (m_craneHost == nullptr) {
        return;
    }
    const QByteArray utf8 = capabilityId.toUtf8();
    crane_mock_host_unregister_capability_id(m_craneHost, detail::asCraneBytes(utf8));
}

QStringList LocalVmlMockHost::registeredCapabilityIds() const {
    QMutexLocker locker(&m_mutex);
    if (m_craneHost == nullptr) {
        return {};
    }
    detail::OwnedCraneBytes out;
    if (crane_mock_host_query(m_craneHost, CRANE_QUERY_CAPABILITY_IDS, 0, out.outPtr()) != CRANE_MOCK_OK
        || out.empty()) {
        return {};
    }
    detail::WireDecoder dec(out.view());
    QStringList ids;
    if (!dec.readStrList(ids)) {
        return {};
    }
    return ids;
}

void LocalVmlMockHost::setCapabilityHook(CapabilityInvokeHandler handler) {
    QMutexLocker locker(&m_mutex);
    m_capabilityHook = std::move(handler);
}

std::optional<QString> LocalVmlMockHost::invokeCapability(
    const QString& capabilityId,
    const QString& method,
    const QString& payloadJson) {
    if (m_craneHost == nullptr) {
        return std::nullopt;
    }
    const QByteArray cidUtf8 = capabilityId.toUtf8();
    const QByteArray methodUtf8 = method.toUtf8();
    const QByteArray payloadUtf8 = payloadJson.toUtf8();
    detail::OwnedCraneBytes result;
    const crane_mock_status st = crane_mock_host_invoke_capability(
        m_craneHost,
        detail::asCraneBytes(cidUtf8),
        detail::asCraneBytes(methodUtf8),
        detail::asCraneBytes(payloadUtf8),
        result.outPtr());
    if (st != CRANE_MOCK_OK) {
        return std::nullopt;
    }
    return result.toQString();
}

void LocalVmlMockHost::setNativeFunctionHook(NativeFunctionHandler handler) {
    QMutexLocker locker(&m_mutex);
    m_nativeFunctionHook = std::move(handler);
}

std::optional<QString> LocalVmlMockHost::invokeNativeFunction(
    TabId tabId,
    NodeId nodeId,
    const QString& functionName,
    const QString& argumentJson) {
    if (m_craneHost == nullptr) {
        return std::nullopt;
    }
    const QByteArray fnUtf8 = functionName.toUtf8();
    const QByteArray argUtf8 = argumentJson.toUtf8();
    detail::OwnedCraneBytes result;
    const crane_mock_status st = crane_mock_host_invoke_native_function(
        m_craneHost,
        tabId,
        nodeId,
        detail::asCraneBytes(fnUtf8),
        detail::asCraneBytes(argUtf8),
        result.outPtr());
    if (st != CRANE_MOCK_OK) {
        return std::nullopt;
    }
    return result.toQString();
}

std::optional<DevToolsInfo> LocalVmlMockHost::startDevTools(const DevToolsOptions& options) {
    QMutexLocker locker(&m_mutex);
    if (m_craneHost == nullptr) {
        return std::nullopt;
    }
    detail::WireEncoder enc;
    enc.writeDevToolsOptions(detail::toWireDevToolsOptions(options));
    detail::OwnedCraneBytes infoOut;
    if (crane_mock_host_start_devtools(m_craneHost, enc.view(), infoOut.outPtr()) != CRANE_MOCK_OK
        || infoOut.empty()) {
        return std::nullopt;
    }
    detail::WireDecoder dec(infoOut.view());
    detail::WireDevToolsInfo wire;
    if (!dec.readDevToolsInfo(wire)) {
        return std::nullopt;
    }
    return detail::fromWireDevToolsInfo(wire);
}

void LocalVmlMockHost::stopDevTools() {
    QMutexLocker locker(&m_mutex);
    if (m_craneHost != nullptr) {
        crane_mock_host_stop_devtools(m_craneHost);
    }
}

std::optional<DevToolsInfo> LocalVmlMockHost::queryDevToolsInfo() const {
    QMutexLocker locker(&m_mutex);
    if (m_craneHost == nullptr) {
        return std::nullopt;
    }
    detail::OwnedCraneBytes out;
    if (crane_mock_host_query(m_craneHost, CRANE_QUERY_DEVTOOLS_INFO, 0, out.outPtr()) != CRANE_MOCK_OK
        || out.empty()) {
        return std::nullopt;
    }
    detail::WireDecoder dec(out.view());
    detail::WireDevToolsInfo wire;
    if (!dec.readDevToolsInfo(wire)) {
        return std::nullopt;
    }
    return detail::fromWireDevToolsInfo(wire);
}

int LocalVmlMockHost::resyncRequestCount() const {
    QMutexLocker locker(&m_mutex);
    return m_resyncRequestCount;
}

int LocalVmlMockHost::flushStorageCount() const {
    QMutexLocker locker(&m_mutex);
    return m_flushStorageCount;
}

QVector<MemoryPressureLevel> LocalVmlMockHost::recordedMemoryPressure() const {
    QMutexLocker locker(&m_mutex);
    return m_recordedMemoryPressure;
}

QVector<ReachabilityState> LocalVmlMockHost::recordedReachability() const {
    QMutexLocker locker(&m_mutex);
    return m_recordedReachability;
}

ClientProfile LocalVmlMockHost::clientProfile() const {
    QMutexLocker locker(&m_mutex);
    return m_profile;
}

void LocalVmlMockHost::setClientProfile(const ClientProfile& profile) {
    QMutexLocker locker(&m_mutex);
    m_profile = profile;
    CapturedEvents discarded;
    CaptureGuard guard(m_capture, discarded);
    pushProfileToCraneLocked(profile, true);
}

QVector<RenderCommit> LocalVmlMockHost::syncClientProfile(const ClientProfile& newProfile) {
    QVector<RenderCommit> emitted;
    {
        QMutexLocker locker(&m_mutex);
        m_profile = newProfile;

        CapturedEvents captured;
        {
            CaptureGuard guard(m_capture, captured);
            pushProfileToCraneLocked(newProfile, true);
        }

        QVector<TabId> tabIds = m_tabs.keys().toVector();
        std::sort(tabIds.begin(), tabIds.end());

        for (TabId tabId : tabIds) {
            auto it = m_tabs.find(tabId);
            if (it == m_tabs.end() || !it->root.has_value()) {
                continue;
            }
            if (auto commit = commitCapturedStyleDiff(it.value(), captured, false); commit.has_value()) {
                emitted.append(*commit);
            }
        }
    }
    return emitted;
}

TabId LocalVmlMockHost::createTab(const QString& initialPath) {
    TabId tabId = kInvalidTabId;
    {
        QMutexLocker locker(&m_mutex);
        if (m_craneHost == nullptr) {
            return kInvalidTabId;
        }
        crane_tab_id craneId = 0;
        if (crane_mock_host_create_tab(m_craneHost, {nullptr, 0}, &craneId) != CRANE_MOCK_OK) {
            return kInvalidTabId;
        }
        tabId = static_cast<TabId>(craneId);

        const crane_viewport_metrics_t metrics{
            static_cast<double>(m_profile.width),
            static_cast<double>(m_profile.height),
            m_profile.scale,
            60.0,
        };
        crane_mock_host_set_viewport(m_craneHost, craneId, metrics);

        TabState state;
        state.id = tabId;
        m_tabs.insert(tabId, std::move(state));
    }
    if (!initialPath.isEmpty()) {
        navigate(tabId, initialPath);
    }
    return tabId;
}

void LocalVmlMockHost::closeTab(TabId tabId) {
    QMutexLocker locker(&m_mutex);
    if (m_craneHost != nullptr) {
        crane_mock_host_close_tab(m_craneHost, tabId);
    }
    m_tabs.remove(tabId);
    for (auto it = m_pendingDialogs.begin(); it != m_pendingDialogs.end();) {
        if (it.value().request.tabId == tabId) {
            it = m_pendingDialogs.erase(it);
        } else {
            ++it;
        }
    }
}

bool LocalVmlMockHost::hasTab(TabId tabId) const {
    QMutexLocker locker(&m_mutex);
    return m_tabs.contains(tabId);
}

QVector<TabId> LocalVmlMockHost::openTabIds() const {
    QMutexLocker locker(&m_mutex);
    QVector<TabId> ids = m_tabs.keys().toVector();
    std::sort(ids.begin(), ids.end());
    return ids;
}

bool LocalVmlMockHost::navigate(TabId tabId, const QString& path) {
    return navigateWithHint(tabId, path, PresentationHint::Push);
}

bool LocalVmlMockHost::navigateWithHint(TabId tabId, const QString& path, PresentationHint hint) {
    QMutexLocker locker(&m_mutex);
    auto it = m_tabs.find(tabId);
    if (it == m_tabs.end()) {
        return false;
    }

    TabState& tab = it.value();
    if (hint == PresentationHint::Replace && tab.historyIndex >= 0 && tab.historyIndex < tab.history.size()) {
        tab.history[tab.historyIndex] = path;
    } else if (hint == PresentationHint::PopToRoot) {
        tab.history = QStringList{path};
        tab.historyIndex = 0;
    } else {
        if (tab.historyIndex >= 0 && tab.historyIndex + 1 < tab.history.size()) {
            tab.history.resize(tab.historyIndex + 1);
        }
        tab.history.append(path);
        tab.historyIndex = static_cast<int>(tab.history.size()) - 1;
    }

    return loadPathIntoTab(tabId, path, static_cast<uint8_t>(hint));
}

bool LocalVmlMockHost::goBack(TabId tabId) {
    return goHistory(tabId, -1);
}

bool LocalVmlMockHost::goForward(TabId tabId) {
    return goHistory(tabId, 1);
}

bool LocalVmlMockHost::goHistory(TabId tabId, qint64 delta) {
    QMutexLocker locker(&m_mutex);
    auto it = m_tabs.find(tabId);
    if (it == m_tabs.end() || it->history.isEmpty() || it->historyIndex < 0) {
        return false;
    }
    const qint64 targetIdx = static_cast<qint64>(it->historyIndex) + delta;
    if (targetIdx < 0 || targetIdx >= static_cast<qint64>(it->history.size())) {
        return false;
    }
    it->historyIndex = static_cast<int>(targetIdx);
    const QString targetPath = it->history[it->historyIndex];
    if (m_craneHost != nullptr) {
        CapturedEvents discarded;
        CaptureGuard guard(m_capture, discarded);
        crane_mock_host_go_history(m_craneHost, tabId, delta);
    }
    return loadPathIntoTab(tabId, targetPath, static_cast<uint8_t>(PresentationHint::Replace));
}

bool LocalVmlMockHost::reload(TabId tabId) {
    QMutexLocker locker(&m_mutex);
    auto it = m_tabs.find(tabId);
    if (it == m_tabs.end() || it->historyIndex < 0 || it->historyIndex >= it->history.size()) {
        return false;
    }
    const QString targetPath = it->history[it->historyIndex];
    return loadPathIntoTab(tabId, targetPath, static_cast<uint8_t>(PresentationHint::Replace));
}

bool LocalVmlMockHost::popToRoot(TabId tabId) {
    QMutexLocker locker(&m_mutex);
    auto it = m_tabs.find(tabId);
    if (it == m_tabs.end() || it->history.isEmpty()) {
        return false;
    }
    const QString rootPath = it->history.first();
    it->history = QStringList{rootPath};
    it->historyIndex = 0;
    return loadPathIntoTab(tabId, rootPath, static_cast<uint8_t>(PresentationHint::PopToRoot));
}

bool LocalVmlMockHost::requestResync(TabId tabId) {
    RenderCommit commit;
    {
        QMutexLocker locker(&m_mutex);
        ++m_resyncRequestCount;
        auto it = m_tabs.find(tabId);
        if (it == m_tabs.end() || !it->root.has_value()) {
            return false;
        }
        if (m_craneHost != nullptr) {
            CapturedEvents discarded;
            CaptureGuard guard(m_capture, discarded);
            crane_mock_host_request_resync(m_craneHost, tabId);
        }
        commit.tabId = tabId;
        commit.revision = ++it->revision;
        commit.ops.append(RenderOp::replaceRoot(*it->root));
        internStyleOpsFromMap(*it->root, it->resolvedModifiersByNode, nullptr, commit.styleTable, commit.ops);
        commit.title = it->title;
        commit.meta = it->meta;
        commit.fontFaces = it->headFontFaces;
        it->lastCommit = commit;
    }
    notifyCommit(commit);
    return true;
}

bool LocalVmlMockHost::canGoBack(TabId tabId) const {
    QMutexLocker locker(&m_mutex);
    const auto it = m_tabs.constFind(tabId);
    return it != m_tabs.cend() && it->historyIndex > 0;
}

bool LocalVmlMockHost::canGoForward(TabId tabId) const {
    QMutexLocker locker(&m_mutex);
    const auto it = m_tabs.constFind(tabId);
    return it != m_tabs.cend()
        && it->historyIndex >= 0
        && (it->historyIndex + 1) < it->history.size();
}

QString LocalVmlMockHost::currentPath(TabId tabId) const {
    QMutexLocker locker(&m_mutex);
    const auto it = m_tabs.constFind(tabId);
    if (it == m_tabs.cend() || it->historyIndex < 0 || it->historyIndex >= it->history.size()) {
        return {};
    }
    return it->history[it->historyIndex];
}

QStringList LocalVmlMockHost::historyEntries(TabId tabId) const {
    QMutexLocker locker(&m_mutex);
    const auto it = m_tabs.constFind(tabId);
    if (it == m_tabs.cend()) {
        return {};
    }
    return it->history;
}

int LocalVmlMockHost::historyIndex(TabId tabId) const {
    QMutexLocker locker(&m_mutex);
    const auto it = m_tabs.constFind(tabId);
    if (it == m_tabs.cend()) {
        return -1;
    }
    return it->historyIndex;
}

std::optional<SubtreeNode> LocalVmlMockHost::nodeSnapshot(TabId tabId) const {
    QMutexLocker locker(&m_mutex);
    const auto it = m_tabs.constFind(tabId);
    if (it == m_tabs.cend()) {
        return std::nullopt;
    }
    return it->root;
}

std::optional<RenderCommit> LocalVmlMockHost::lastCommit(TabId tabId) const {
    QMutexLocker locker(&m_mutex);
    const auto it = m_tabs.constFind(tabId);
    if (it == m_tabs.cend()) {
        return std::nullopt;
    }
    return it->lastCommit;
}

std::optional<LifecycleTemplate> LocalVmlMockHost::lastLifecycleTemplate(TabId tabId) const {
    QMutexLocker locker(&m_mutex);
    const auto it = m_tabs.constFind(tabId);
    if (it == m_tabs.cend()) {
        return std::nullopt;
    }
    return it->lastLifecycleTemplate;
}

std::optional<RenderCommit> LocalVmlMockHost::emitOps(TabId tabId, const QVector<RenderOp>& ops) {
    return emitOpsImpl(tabId, ops, std::nullopt);
}

std::optional<RenderCommit> LocalVmlMockHost::emitOpsWithSequence(
    TabId tabId,
    const QVector<RenderOp>& ops,
    quint64 explicitSequence) {
    return emitOpsImpl(tabId, ops, explicitSequence);
}

std::optional<RenderCommit> LocalVmlMockHost::emitOpsImpl(
    TabId tabId,
    const QVector<RenderOp>& ops,
    std::optional<quint64> explicitSequence) {
    RenderCommit committed;
    {
        QMutexLocker locker(&m_mutex);
        auto it = m_tabs.find(tabId);
        if (it == m_tabs.end() || m_craneHost == nullptr) {
            return std::nullopt;
        }
        TabState& tab = it.value();

        // Clone live DOM state so validation & translation to Crane wire ops are strictly atomic.
        std::optional<SubtreeNode> workingRoot = tab.root;
        QHash<NodeId, SubtreeNode> workingDetached = tab.detachedNodes;
        QVector<detail::WireRenderOp> wireOps;
        wireOps.reserve(ops.size());
        bool sawReplaceRoot = false;

        for (const RenderOp& op : ops) {
            bool ok = true;
            op.visit([&](const auto& payload) {
                using T = std::decay_t<decltype(payload)>;
                if constexpr (std::is_same_v<T, ReplaceRootOp>) {
                    workingRoot = payload.root;
                    workingDetached.clear();
                    sawReplaceRoot = true;

                    detail::WireRenderOp wop;
                    wop.tag = detail::WireRenderOp::Tag::ResetDocument;
                    wop.subtree = detail::toWireSubtreeNode(payload.root);
                    normalizeWireInlineStyles(wop.subtree);
                    wireOps.append(std::move(wop));
                } else if constexpr (std::is_same_v<T, CreateNodeOp>) {
                    if (payload.node.id == kInvalidNodeId
                        || existsAnywhere(workingRoot, workingDetached, payload.node.id)) {
                        ok = false;
                        return;
                    }
                    workingDetached.insert(payload.node.id, payload.node);
                } else if constexpr (std::is_same_v<T, InsertChildOp>) {
                    if (!workingRoot.has_value()) {
                        ok = false;
                        return;
                    }
                    SubtreeNode* parent = workingRoot->findById(payload.parentId);
                    if (parent == nullptr) {
                        ok = false;
                        return;
                    }

                    std::optional<SubtreeNode> childNode;
                    bool wasMovedFromTree = false;
                    if (payload.node.has_value()) {
                        if (payload.node->id == kInvalidNodeId
                            || existsAnywhere(workingRoot, workingDetached, payload.node->id)) {
                            ok = false;
                            return;
                        }
                        childNode = *payload.node;
                    } else if (workingDetached.contains(payload.childId)) {
                        childNode = workingDetached.take(payload.childId);
                    } else if (payload.childId != kInvalidNodeId
                               && payload.childId != workingRoot->id) {
                        const SubtreeNode* existing = workingRoot->findById(payload.childId);
                        if (existing == nullptr || nodeContainsId(*existing, payload.parentId)) {
                            ok = false;
                            return;
                        }
                        childNode = extractNodeById(*workingRoot, payload.childId);
                        parent = workingRoot->findById(payload.parentId);
                        wasMovedFromTree = true;
                    }

                    if (!childNode.has_value() || parent == nullptr) {
                        ok = false;
                        return;
                    }

                    std::optional<uint64_t> prevSiblingId;
                    if (payload.index < 0 || payload.index >= parent->children.size()) {
                        if (!parent->children.isEmpty()) {
                            prevSiblingId = parent->children.back().id;
                        }
                    } else if (payload.index > 0) {
                        prevSiblingId = parent->children[payload.index - 1].id;
                    }

                    if (wasMovedFromTree) {
                        detail::WireRenderOp rmOp;
                        rmOp.tag = detail::WireRenderOp::Tag::RemoveNode;
                        rmOp.nodeId = childNode->id;
                        wireOps.append(std::move(rmOp));
                    }

                    detail::WireRenderOp insOp;
                    insOp.tag = detail::WireRenderOp::Tag::InsertSubtree;
                    insOp.parentId = payload.parentId;
                    insOp.optionalNodeId = prevSiblingId;
                    insOp.subtree = detail::toWireSubtreeNode(*childNode);
                    normalizeWireInlineStyles(insOp.subtree);
                    wireOps.append(std::move(insOp));

                    if (payload.index < 0 || payload.index >= parent->children.size()) {
                        parent->children.append(std::move(*childNode));
                    } else {
                        parent->children.insert(payload.index, std::move(*childNode));
                    }
                } else if constexpr (std::is_same_v<T, RemoveNodeOp>) {
                    if (!workingRoot.has_value() || payload.nodeId == workingRoot->id) {
                        ok = false;
                        return;
                    }
                    if (!removeNodeById(*workingRoot, payload.nodeId)) {
                        ok = false;
                        return;
                    }
                    detail::WireRenderOp wop;
                    wop.tag = detail::WireRenderOp::Tag::RemoveNode;
                    wop.nodeId = payload.nodeId;
                    wireOps.append(std::move(wop));
                } else if constexpr (std::is_same_v<T, SetAttributeOp>) {
                    SubtreeNode* target = findMutableNode(workingRoot, workingDetached, payload.nodeId);
                    if (target == nullptr) {
                        ok = false;
                        return;
                    }
                    target->attributes.insert(payload.name, payload.value);
                    if (!workingDetached.contains(payload.nodeId)) {
                        detail::WireRenderOp wop;
                        wop.tag = detail::WireRenderOp::Tag::SetAttribute;
                        wop.nodeId = payload.nodeId;
                        wop.name = payload.name;
                        wop.value = (payload.name == QLatin1StringView("style")
                                     && payload.value.contains(QLatin1StringView("attr("), Qt::CaseInsensitive))
                            ? detail::normalizeUntypedVssAttrCalls(payload.value)
                            : payload.value;
                        wireOps.append(std::move(wop));
                    }
                } else if constexpr (std::is_same_v<T, RemoveAttributeOp>) {
                    SubtreeNode* target = findMutableNode(workingRoot, workingDetached, payload.nodeId);
                    if (target == nullptr) {
                        ok = false;
                        return;
                    }
                    target->attributes.remove(payload.name);
                    if (!workingDetached.contains(payload.nodeId)) {
                        detail::WireRenderOp wop;
                        wop.tag = detail::WireRenderOp::Tag::RemoveAttribute;
                        wop.nodeId = payload.nodeId;
                        wop.name = payload.name;
                        wireOps.append(std::move(wop));
                    }
                } else if constexpr (std::is_same_v<T, SetTextOp>) {
                    SubtreeNode* target = findMutableNode(workingRoot, workingDetached, payload.nodeId);
                    if (target == nullptr) {
                        ok = false;
                        return;
                    }
                    target->text = payload.text;
                    if (!workingDetached.contains(payload.nodeId)) {
                        detail::WireRenderOp wop;
                        wop.tag = detail::WireRenderOp::Tag::SetText;
                        wop.nodeId = payload.nodeId;
                        wop.value = payload.text;
                        wireOps.append(std::move(wop));
                    }
                } else if constexpr (std::is_same_v<T, SetInternedStylesOp>) {
                    if (!existsAnywhere(workingRoot, workingDetached, payload.nodeId)) {
                        ok = false;
                    }
                } else if constexpr (std::is_same_v<T, ClearStylesOp>) {
                    if (!existsAnywhere(workingRoot, workingDetached, payload.nodeId)) {
                        ok = false;
                    }
                } else if constexpr (std::is_same_v<T, SetControlStateOp>) {
                    SubtreeNode* target = findMutableNode(workingRoot, workingDetached, payload.nodeId);
                    if (target == nullptr) {
                        ok = false;
                        return;
                    }
                    target->controlState = payload.state;
                    if (!workingDetached.contains(payload.nodeId)) {
                        detail::WireRenderOp wop;
                        wop.tag = detail::WireRenderOp::Tag::SetControlState;
                        wop.nodeId = payload.nodeId;
                        wop.controlState = detail::toWireControlState(payload.state);
                        wireOps.append(std::move(wop));
                    }
                } else if constexpr (std::is_same_v<T, SetFocusOp>) {
                    if (payload.nodeId.has_value()
                        && !existsAnywhere(workingRoot, workingDetached, *payload.nodeId)) {
                        ok = false;
                        return;
                    }
                    detail::WireRenderOp wop;
                    wop.tag = detail::WireRenderOp::Tag::SetFocus;
                    wop.optionalNodeId = payload.nodeId;
                    wireOps.append(std::move(wop));
                } else if constexpr (std::is_same_v<T, SetInteractionStatesOp>) {
                    SubtreeNode* target = findMutableNode(workingRoot, workingDetached, payload.nodeId);
                    if (target == nullptr) {
                        ok = false;
                        return;
                    }
                    target->interactionStates = payload.states;
                    if (!workingDetached.contains(payload.nodeId)) {
                        detail::WireRenderOp wop;
                        wop.tag = detail::WireRenderOp::Tag::SetInteractionStates;
                        wop.nodeId = payload.nodeId;
                        wop.interactionStates = payload.states;
                        wireOps.append(std::move(wop));
                    }
                } else if constexpr (std::is_same_v<T, ScrollToOp>) {
                    if (!existsAnywhere(workingRoot, workingDetached, payload.nodeId)) {
                        ok = false;
                        return;
                    }
                    detail::WireRenderOp wop;
                    wop.tag = detail::WireRenderOp::Tag::ScrollTo;
                    wop.nodeId = payload.nodeId;
                    wop.scrollX = payload.x;
                    wop.scrollY = payload.y;
                    wop.animated = payload.animated;
                    wireOps.append(std::move(wop));
                } else if constexpr (std::is_same_v<T, ScrollIntoViewOp>) {
                    if (!existsAnywhere(workingRoot, workingDetached, payload.nodeId)) {
                        ok = false;
                        return;
                    }
                    detail::WireRenderOp wop;
                    wop.tag = detail::WireRenderOp::Tag::ScrollIntoView;
                    wop.nodeId = payload.nodeId;
                    wop.scrollAnchor = static_cast<uint8_t>(payload.anchor);
                    wop.animated = payload.animated;
                    wireOps.append(std::move(wop));
                } else if constexpr (std::is_same_v<T, SetResolvedStylesOp>) {
                    if (!existsAnywhere(workingRoot, workingDetached, payload.nodeId)) {
                        ok = false;
                        return;
                    }
                    detail::WireRenderOp wop;
                    wop.tag = detail::WireRenderOp::Tag::SetResolvedStyles;
                    wop.nodeId = payload.nodeId;
                    wop.styleStatements = payload.statements;
                    wireOps.append(std::move(wop));
                }
            });

            if (!ok) {
                return std::nullopt;
            }
        }

        // Dispatch translated structural ops to Crane and capture its incremental VSS diff.
        CapturedEvents captured;
        if (!wireOps.isEmpty()) {
            detail::WireEncoder opsEnc;
            opsEnc.writeU32(static_cast<uint32_t>(wireOps.size()));
            for (const auto& wop : wireOps) {
                opsEnc.writeRenderOp(wop);
            }
            CaptureGuard guard(m_capture, captured);
            if (crane_mock_host_emit_ops(
                    m_craneHost,
                    tabId,
                    opsEnc.view(),
                    explicitSequence.has_value(),
                    explicitSequence.value_or(0),
                    nullptr) != CRANE_MOCK_OK) {
                return std::nullopt;
            }
        }

        // Commit mutated DOM atomically.
        tab.root = std::move(workingRoot);
        tab.detachedNodes = std::move(workingDetached);

        // Update evalState for SetFocus / SetInteractionStates ops.
        for (const RenderOp& op : ops) {
            if (op.is<SetFocusOp>()) {
                tab.evalState.focusedNodeId = op.as<SetFocusOp>().nodeId;
            } else if (op.is<SetInteractionStatesOp>()) {
                const auto& st = op.as<SetInteractionStatesOp>();
                if ((st.states & InteractionStateBits::kHover) != 0u) {
                    tab.evalState.hoveredNodeIds.insert(st.nodeId);
                } else {
                    tab.evalState.hoveredNodeIds.remove(st.nodeId);
                }
                if ((st.states & InteractionStateBits::kActive) != 0u) {
                    tab.evalState.activeNodeIds.insert(st.nodeId);
                } else {
                    tab.evalState.activeNodeIds.remove(st.nodeId);
                }
                if ((st.states & InteractionStateBits::kFocus) != 0u) {
                    tab.evalState.focusedNodeId = st.nodeId;
                } else if (tab.evalState.focusedNodeId == st.nodeId) {
                    tab.evalState.focusedNodeId.reset();
                }
            }
        }

        // Prune interactive pseudo-state for removed nodes.
        if (tab.root.has_value()) {
            if (tab.evalState.focusedNodeId.has_value()
                && tab.root->findById(*tab.evalState.focusedNodeId) == nullptr) {
                tab.evalState.focusedNodeId.reset();
            }
            for (auto hIt = tab.evalState.hoveredNodeIds.begin(); hIt != tab.evalState.hoveredNodeIds.end();) {
                if (tab.root->findById(*hIt) == nullptr) {
                    hIt = tab.evalState.hoveredNodeIds.erase(hIt);
                } else {
                    ++hIt;
                }
            }
            for (auto aIt = tab.evalState.activeNodeIds.begin(); aIt != tab.evalState.activeNodeIds.end();) {
                if (tab.root->findById(*aIt) == nullptr) {
                    aIt = tab.evalState.activeNodeIds.erase(aIt);
                } else {
                    ++aIt;
                }
            }
        } else {
            tab.evalState = {};
        }

        committed.tabId = tabId;
        if (explicitSequence.has_value()) {
            tab.revision = *explicitSequence;
            committed.revision = *explicitSequence;
        } else {
            committed.revision = ++tab.revision;
        }
        committed.ops = ops;
        committed.title = tab.title;
        committed.meta = tab.meta;
        committed.fontFaces = mergeFontFaces(tab.headFontFaces, captured.fontFaces);
        committed.diagnostics = captured.diagnostics;

        if (tab.root.has_value()) {
            QHash<NodeId, QStringList> nextStyles = sawReplaceRoot
                ? QHash<NodeId, QStringList>{}
                : tab.resolvedModifiersByNode;
            applyCapturedStyleCommits(tabId, captured.commits, nextStyles);

            const QHash<NodeId, QStringList>* prevPtr = sawReplaceRoot ? nullptr : &tab.resolvedModifiersByNode;
            internStyleOpsFromMap(*tab.root, nextStyles, prevPtr, committed.styleTable, committed.ops);
            tab.resolvedModifiersByNode = std::move(nextStyles);
        } else {
            tab.resolvedModifiersByNode.clear();
        }

        tab.lastCommit = committed;
    }

    notifyCommit(committed);
    return committed;
}

std::optional<RenderCommit> LocalVmlMockHost::setFocusedNode(
    TabId tabId,
    std::optional<NodeId> nodeId) {
    QMutexLocker locker(&m_mutex);
    auto it = m_tabs.find(tabId);
    if (it == m_tabs.end() || m_craneHost == nullptr) {
        return std::nullopt;
    }
    it->evalState.focusedNodeId = nodeId;

    detail::WireInputEvent ev;
    ev.tag = detail::WireInputEvent::Tag::Focus;
    ev.optionalNodeId = nodeId.has_value() ? std::optional<uint64_t>(*nodeId) : std::nullopt;
    detail::WireEncoder enc;
    enc.writeInputEvent(ev);

    CapturedEvents captured;
    {
        CaptureGuard guard(m_capture, captured);
        crane_mock_host_dispatch_input(m_craneHost, tabId, enc.view());
    }
    return commitCapturedStyleDiff(it.value(), captured, false);
}

std::optional<RenderCommit> LocalVmlMockHost::setHoveredNode(
    TabId tabId,
    NodeId nodeId,
    bool hovered) {
    QMutexLocker locker(&m_mutex);
    auto it = m_tabs.find(tabId);
    if (it == m_tabs.end() || m_craneHost == nullptr) {
        return std::nullopt;
    }
    if (hovered) {
        it->evalState.hoveredNodeIds.insert(nodeId);
    } else {
        it->evalState.hoveredNodeIds.remove(nodeId);
    }

    detail::WireInputEvent ev;
    ev.tag = detail::WireInputEvent::Tag::Hover;
    ev.nodeId = nodeId;
    ev.flag = hovered;
    detail::WireEncoder enc;
    enc.writeInputEvent(ev);

    CapturedEvents captured;
    {
        CaptureGuard guard(m_capture, captured);
        crane_mock_host_dispatch_input(m_craneHost, tabId, enc.view());
    }
    return commitCapturedStyleDiff(it.value(), captured, false);
}

std::optional<RenderCommit> LocalVmlMockHost::setActiveNode(
    TabId tabId,
    NodeId nodeId,
    bool active) {
    QMutexLocker locker(&m_mutex);
    auto it = m_tabs.find(tabId);
    if (it == m_tabs.end() || m_craneHost == nullptr) {
        return std::nullopt;
    }
    if (active) {
        it->evalState.activeNodeIds.insert(nodeId);
    } else {
        it->evalState.activeNodeIds.remove(nodeId);
    }

    uint32_t bits = 0;
    if (it->evalState.focusedNodeId.has_value() && *it->evalState.focusedNodeId == nodeId) {
        bits |= detail::InteractionBits::kFocus;
    }
    if (it->evalState.hoveredNodeIds.contains(nodeId)) {
        bits |= detail::InteractionBits::kHover;
    }
    if (it->evalState.activeNodeIds.contains(nodeId)) {
        bits |= detail::InteractionBits::kActive;
    }

    detail::WireRenderOp wop;
    wop.tag = detail::WireRenderOp::Tag::SetInteractionStates;
    wop.nodeId = nodeId;
    wop.interactionStates = bits;
    detail::WireEncoder opsEnc;
    opsEnc.writeU32(1u);
    opsEnc.writeRenderOp(wop);

    CapturedEvents captured;
    {
        CaptureGuard guard(m_capture, captured);
        (void)crane_mock_host_emit_ops(m_craneHost, tabId, opsEnc.view(), false, 0, nullptr);
    }
    return commitCapturedStyleDiff(it.value(), captured, false);
}

void LocalVmlMockHost::setInputHandler(InputEventHandler handler) {
    QMutexLocker locker(&m_mutex);
    m_inputHandler = std::move(handler);
}

void LocalVmlMockHost::dispatchInputEvent(const InputEvent& event) {
    if (event.kind == InputEvent::Kind::FocusChanged) {
        if (event.focused) {
            setFocusedNode(event.tabId, event.nodeId);
        } else {
            bool shouldClear = false;
            {
                QMutexLocker locker(&m_mutex);
                if (const auto it = m_tabs.constFind(event.tabId); it != m_tabs.cend()) {
                    shouldClear = (it->evalState.focusedNodeId == event.nodeId);
                }
            }
            if (shouldClear) {
                setFocusedNode(event.tabId, std::nullopt);
            }
        }
    } else if (event.kind == InputEvent::Kind::Hover) {
        setHoveredNode(event.tabId, event.nodeId, event.hovering);
    } else {
        QMutexLocker locker(&m_mutex);
        if (m_craneHost != nullptr && m_tabs.contains(event.tabId)) {
            detail::WireEncoder enc;
            enc.writeInputEvent(detail::toWireInputEvent(event));
            CapturedEvents discarded;
            CaptureGuard guard(m_capture, discarded);
            crane_mock_host_dispatch_input(m_craneHost, event.tabId, enc.view());
        }
    }

    InputEventHandler handlerCopy;
    {
        QMutexLocker locker(&m_mutex);
        handlerCopy = m_inputHandler;
    }
    if (handlerCopy) {
        handlerCopy(event);
    }
}

quint64 LocalVmlMockHost::requestDialog(
    TabId tabId,
    DialogKind kind,
    const QString& title,
    const QString& message,
    const QString& defaultText,
    const QString& confirmLabel,
    const QString& cancelLabel,
    DialogResponseHandler perRequestCallback) {
    DialogRequest req;
    {
        QMutexLocker locker(&m_mutex);
        req.requestId = m_nextDialogId++;
        req.tabId = tabId;
        req.kind = kind;
        req.title = title;
        req.message = message;
        req.defaultText = defaultText;
        req.confirmLabel = confirmLabel;
        req.cancelLabel = cancelLabel;
        m_pendingDialogs.insert(req.requestId, PendingDialog{req, std::move(perRequestCallback)});

        if (m_craneHost != nullptr && m_tabs.contains(tabId)) {
            detail::WireDialogRequest wreq;
            wreq.id = req.requestId;
            wreq.tabId = tabId;
            switch (kind) {
            case DialogKind::Alert: wreq.kind = 0u; break;
            case DialogKind::Confirm: wreq.kind = 1u; break;
            case DialogKind::Prompt: wreq.kind = 2u; break;
            }
            wreq.message = message;
            wreq.defaultText = defaultText;
            detail::WireEncoder enc;
            enc.writeDialogRequest(wreq);
            CapturedEvents discarded;
            CaptureGuard guard(m_capture, discarded);
            crane_mock_host_emit_dialog(m_craneHost, enc.view());
        }
    }
    notifyDialogRequest(req);
    return req.requestId;
}

bool LocalVmlMockHost::respondDialog(const DialogResponse& response) {
    DialogResponse normalized = response;
    DialogResponseHandler perRequestCallback;
    {
        QMutexLocker locker(&m_mutex);
        const auto it = m_pendingDialogs.find(response.requestId);
        if (it == m_pendingDialogs.end()) {
            return false;
        }
        if (normalized.tabId == kInvalidTabId) {
            normalized.tabId = it.value().request.tabId;
        }
        perRequestCallback = std::move(it.value().callback);
        m_pendingDialogs.erase(it);

        if (m_craneHost != nullptr) {
            detail::WireDialogResponse wresp;
            wresp.accepted = normalized.accepted;
            wresp.text = normalized.inputText;
            detail::WireEncoder enc;
            enc.writeDialogResponse(wresp);
            crane_mock_host_respond_dialog(m_craneHost, normalized.requestId, enc.view());
        }
    }
    notifyDialogResponse(normalized, std::move(perRequestCallback));
    return true;
}

QVector<DialogRequest> LocalVmlMockHost::pendingDialogs(TabId tabId) const {
    QMutexLocker locker(&m_mutex);
    QVector<DialogRequest> result;
    for (auto it = m_pendingDialogs.cbegin(); it != m_pendingDialogs.cend(); ++it) {
        if (tabId == kInvalidTabId || it.value().request.tabId == tabId) {
            result.append(it.value().request);
        }
    }
    std::sort(result.begin(), result.end(), [](const DialogRequest& a, const DialogRequest& b) {
        return a.requestId < b.requestId;
    });
    return result;
}

ConnectionState LocalVmlMockHost::connectionState() const {
    QMutexLocker locker(&m_mutex);
    return m_connectionState;
}

quint64 LocalVmlMockHost::addCommitListener(CommitListener listener) {
    QMutexLocker locker(&m_mutex);
    const quint64 token = m_nextListenerToken++;
    m_commitListeners.insert(token, std::move(listener));
    return token;
}

void LocalVmlMockHost::removeCommitListener(quint64 token) {
    QMutexLocker locker(&m_mutex);
    m_commitListeners.remove(token);
}

quint64 LocalVmlMockHost::addNavigationListener(NavigationListener listener) {
    QMutexLocker locker(&m_mutex);
    const quint64 token = m_nextListenerToken++;
    m_navigationListeners.insert(token, std::move(listener));
    return token;
}

void LocalVmlMockHost::removeNavigationListener(quint64 token) {
    QMutexLocker locker(&m_mutex);
    m_navigationListeners.remove(token);
}

quint64 LocalVmlMockHost::addDialogListener(DialogListener listener) {
    QMutexLocker locker(&m_mutex);
    const quint64 token = m_nextListenerToken++;
    m_dialogListeners.insert(token, std::move(listener));
    return token;
}

void LocalVmlMockHost::removeDialogListener(quint64 token) {
    QMutexLocker locker(&m_mutex);
    m_dialogListeners.remove(token);
}

quint64 LocalVmlMockHost::addDialogResponseListener(DialogResponseHandler listener) {
    QMutexLocker locker(&m_mutex);
    const quint64 token = m_nextListenerToken++;
    m_dialogResponseListeners.insert(token, std::move(listener));
    return token;
}

void LocalVmlMockHost::removeDialogResponseListener(quint64 token) {
    QMutexLocker locker(&m_mutex);
    m_dialogResponseListeners.remove(token);
}

quint64 LocalVmlMockHost::addConnectionStateListener(ConnectionStateListener listener) {
    QMutexLocker locker(&m_mutex);
    const quint64 token = m_nextListenerToken++;
    m_connectionStateListeners.insert(token, std::move(listener));
    return token;
}

void LocalVmlMockHost::removeConnectionStateListener(quint64 token) {
    QMutexLocker locker(&m_mutex);
    m_connectionStateListeners.remove(token);
}

bool LocalVmlMockHost::loadPathIntoTab(TabId tabId, const QString& path, uint8_t presentationHint) {
    NavigationEvent startedEv;
    startedEv.tabId = tabId;
    startedEv.kind = NavigationEventKind::Started;
    startedEv.path = path;
    startedEv.statusCode = 0;
    startedEv.presentationHint = static_cast<PresentationHint>(presentationHint);
    notifyNavigation(startedEv);

    auto tabIt = m_tabs.find(tabId);
    if (tabIt == m_tabs.end()) {
        return false;
    }
    TabState& tab = tabIt.value();

    // Offline path: check PWA cache first, fall back to Disconnected lifecycle template on miss.
    if (isSimulatedOffline()) {
        setConnectionStateLocked(ConnectionState::Disconnected);
        if (const auto cacheIt = m_cache.constFind(path); cacheIt != m_cache.cend()) {
            return renderDocumentIntoTab(tab, cacheIt->body, path, 200, true, presentationHint);
        }
        renderLifecycleFallbackIntoTab(
            tab,
            LifecycleTemplateKind::Disconnected,
            path,
            0,
            QStringLiteral("Offline and route '%1' is not cached.").arg(path));
        return false;
    }

    // Check explicit simulated HTTP status override (e.g., 503 or 404).
    if (const auto overrideIt = m_statusOverrides.constFind(path); overrideIt != m_statusOverrides.cend()) {
        const int code = overrideIt.value();
        if (code == 404) {
            renderLifecycleFallbackIntoTab(
                tab,
                LifecycleTemplateKind::NotFound,
                path,
                404,
                QStringLiteral("Simulated HTTP 404 for '%1'.").arg(path));
            return false;
        }
        if (code >= 400) {
            setConnectionStateLocked(ConnectionState::Error);
            renderLifecycleFallbackIntoTab(
                tab,
                LifecycleTemplateKind::Error,
                path,
                code,
                QStringLiteral("Simulated HTTP %1 for '%2'.").arg(code).arg(path));
            return false;
        }
    }

    const auto routeIt = m_routes.constFind(path);
    if (routeIt == m_routes.cend()) {
        renderLifecycleFallbackIntoTab(
            tab,
            LifecycleTemplateKind::NotFound,
            path,
            404,
            QStringLiteral("Route '%1' not found.").arg(path));
        return false;
    }

    const MockRouteResponse response = routeIt.value()(m_profile);
    if (response.statusCode == 404) {
        renderLifecycleFallbackIntoTab(
            tab,
            LifecycleTemplateKind::NotFound,
            path,
            404,
            QStringLiteral("Route '%1' returned HTTP 404.").arg(path));
        return false;
    }
    if (response.statusCode >= 400) {
        setConnectionStateLocked(ConnectionState::Error);
        renderLifecycleFallbackIntoTab(
            tab,
            LifecycleTemplateKind::Error,
            path,
            response.statusCode,
            QStringLiteral("Route '%1' returned HTTP %2.").arg(path).arg(response.statusCode));
        return false;
    }

    setConnectionStateLocked(ConnectionState::Connected);
    if (response.cacheable && response.statusCode == 200) {
        m_cache.insert(path, CachedEntry{response.contentType, response.body});
        if (m_craneHost != nullptr) {
            const QByteArray pathUtf8 = path.toUtf8();
            const QByteArray vmlUtf8 = detail::normalizeVmlInlineStyleAttrCalls(response.body).toUtf8();
            (void)crane_mock_host_register_route(
                m_craneHost,
                detail::asCraneBytes(pathUtf8),
                detail::asCraneBytes(vmlUtf8),
                true);
        }
    }

    return renderDocumentIntoTab(tab, response.body, path, response.statusCode, false, presentationHint);
}

bool LocalVmlMockHost::renderDocumentIntoTab(
    TabState& tab,
    const QString& vmlBody,
    const QString& path,
    int statusCode,
    bool fromCache,
    uint8_t presentationHint) {
    if (m_craneHost == nullptr) {
        return false;
    }

    QVector<Diagnostic> diagnostics;
    QString doctype;
    if (!detail::validateQtVmlDoctypeProlog(vmlBody, doctype, diagnostics)) {
        const QString errMsg = diagnostics.isEmpty()
            ? QStringLiteral("Invalid VML doctype for '%1'.").arg(path)
            : diagnostics.first().message;
        renderLifecycleFallbackIntoTab(tab, LifecycleTemplateKind::Error, path, 500, errMsg);
        return false;
    }

    const QString normalizedVml = detail::normalizeVmlInlineStyleAttrCalls(vmlBody);
    const QByteArray pathUtf8 = path.toUtf8();
    const QByteArray vmlUtf8 = normalizedVml.toUtf8();

    if (fromCache) {
        // Ensure Crane's offline route cache holds the exact cached body before offline load_vml_ex.
        (void)crane_mock_host_register_route(
            m_craneHost,
            detail::asCraneBytes(pathUtf8),
            detail::asCraneBytes(vmlUtf8),
            true);
    }

    CapturedEvents captured;
    detail::OwnedCraneBytes commitWire;
    crane_mock_status status = CRANE_MOCK_ERR_INTERNAL;
    {
        CaptureGuard guard(m_capture, captured);
        status = crane_mock_host_load_vml_ex(
            m_craneHost,
            tab.id,
            detail::asCraneBytes(pathUtf8),
            detail::asCraneBytes(vmlUtf8),
            presentationHint,
            commitWire.outPtr());
    }

    if (status != CRANE_MOCK_OK || commitWire.empty()) {
        renderLifecycleFallbackIntoTab(
            tab,
            LifecycleTemplateKind::Error,
            path,
            500,
            QStringLiteral("Failed to parse VML for '%1'.").arg(path));
        return false;
    }

    detail::WireDecoder dec(commitWire.view());
    detail::WireRenderCommit wireCommit;
    if (!dec.readRenderCommit(wireCommit)) {
        renderLifecycleFallbackIntoTab(
            tab,
            LifecycleTemplateKind::Error,
            path,
            500,
            QStringLiteral("Failed to decode Crane commit for '%1'.").arg(path));
        return false;
    }

    const detail::WireSubtreeNode* resetTree = nullptr;
    for (const auto& op : wireCommit.ops) {
        if (op.tag == detail::WireRenderOp::Tag::ResetDocument) {
            resetTree = &op.subtree;
            break;
        }
    }
    if (resetTree == nullptr) {
        renderLifecycleFallbackIntoTab(
            tab,
            LifecycleTemplateKind::Error,
            path,
            500,
            QStringLiteral("Crane commit missing ResetDocument op for '%1'.").arg(path));
        return false;
    }

    ParsedVmlDocument doc;
    QHash<NodeId, QStringList> resolvedStyles;
    if (!detail::extractVmlDocumentFromWire(
            *resetTree,
            1,
            doctype,
            doc,
            diagnostics,
            &resolvedStyles)) {
        const QString errMsg = diagnostics.isEmpty()
            ? QStringLiteral("Failed to extract VML document for '%1'.").arg(path)
            : diagnostics.first().message;
        renderLifecycleFallbackIntoTab(tab, LifecycleTemplateKind::Error, path, 500, errMsg);
        return false;
    }

    // Update 4-tier lifecycle store from <head> (replacing live templates and persisting).
    m_lifecycleTemplates.updateFromHead(doc.head.lifecycleTemplates, true);

    // Emit Info diagnostics for any foreign-dialect <link> skipped by Crane.
    for (const auto& link : doc.head.links) {
        if (link.isStylesheet() && !link.type.isEmpty()) {
            if (classifyStylesheetContentType(link.type, m_capabilities.dialect())
                == StylesheetContentTypeStatus::DialectMismatch) {
                diagnostics.append(Diagnostic{
                    DiagnosticSeverity::Info,
                    QStringLiteral("VSS_DIALECT_MISMATCH"),
                    QStringLiteral("Skipping linked stylesheet '%1' with mismatched type '%2'.")
                        .arg(link.href, link.type),
                    std::nullopt,
                });
            }
        }
    }
    diagnostics.append(captured.diagnostics);

    tab.root = doc.root;
    tab.detachedNodes.clear();
    tab.headFontFaces = doc.head.fontFaces;
    tab.title = doc.head.title;
    tab.meta = doc.head.meta;
    tab.resolvedModifiersByNode = resolvedStyles;
    tab.evalState = {};
    tab.lastLifecycleTemplate.reset();

    RenderCommit commit;
    commit.tabId = tab.id;
    commit.revision = ++tab.revision;
    commit.ops.append(RenderOp::replaceRoot(doc.root));
    internStyleOpsFromMap(doc.root, resolvedStyles, nullptr, commit.styleTable, commit.ops);
    commit.diagnostics = std::move(diagnostics);
    commit.fontFaces = mergeFontFaces(tab.headFontFaces, captured.fontFaces);
    commit.title = tab.title;
    commit.meta = tab.meta;

    tab.lastCommit = commit;
    notifyCommit(commit);
    NavigationEvent navEv;
    navEv.tabId = tab.id;
    navEv.kind = NavigationEventKind::Committed;
    navEv.path = path;
    navEv.statusCode = statusCode;
    navEv.fromCache = fromCache;
    navEv.presentationHint = static_cast<PresentationHint>(presentationHint);
    navEv.entryIndex = tab.historyIndex;
    navEv.entryKey = QStringLiteral("%1#%2").arg(path).arg(tab.historyIndex);
    navEv.title = tab.title;
    notifyNavigation(navEv);
    return true;
}

void LocalVmlMockHost::renderLifecycleFallbackIntoTab(
    TabState& tab,
    LifecycleTemplateKind kind,
    const QString& path,
    int statusCode,
    const QString& errorMessage) {
    LifecycleTemplate resolved = m_lifecycleTemplates.resolve(kind);
    if (!resolved.parsedRoot.has_value() && !resolved.vmlMarkup.isEmpty()) {
        const VmlParseResult parsed = VmlParser::parse(resolved.vmlMarkup, 1);
        if (parsed.ok && parsed.document.has_value()) {
            resolved.parsedRoot = parsed.document->root;
        }
    }
    tab.lastLifecycleTemplate = resolved;

    const bool shouldReplaceRoot =
        resolved.effectivePresentation() == LifecyclePresentation::Replace
        || !tab.root.has_value();

    if (shouldReplaceRoot && resolved.parsedRoot.has_value()) {
        tab.root = *resolved.parsedRoot;
        tab.detachedNodes.clear();
        tab.headFontFaces.clear();
        tab.resolvedModifiersByNode.clear();
        tab.evalState = {};

        // Keep Crane's live MutableTree synchronized with the fallback root.
        if (m_craneHost != nullptr) {
            detail::WireRenderOp resetOp;
            resetOp.tag = detail::WireRenderOp::Tag::ResetDocument;
            resetOp.subtree = detail::toWireSubtreeNode(*resolved.parsedRoot);
            detail::WireEncoder opsEnc;
            opsEnc.writeU32(1u);
            opsEnc.writeRenderOp(resetOp);
            CapturedEvents discarded;
            CaptureGuard guard(m_capture, discarded);
            (void)crane_mock_host_emit_ops(m_craneHost, tab.id, opsEnc.view(), false, 0, nullptr);
        }

        RenderCommit commit;
        commit.tabId = tab.id;
        commit.revision = ++tab.revision;
        commit.isLifecycleFallback = true;
        commit.ops.append(RenderOp::replaceRoot(*resolved.parsedRoot));
        commit.diagnostics.append(Diagnostic{
            DiagnosticSeverity::Warning,
            QStringLiteral("FYRE_LIFECYCLE_FALLBACK"),
            QStringLiteral("Rendered lifecycle template '%1' from tier '%2': %3")
                .arg(toWireString(resolved.kind), toWireString(resolved.sourceTier), errorMessage),
            std::nullopt,
        });
        tab.lastCommit = commit;
        notifyCommit(commit);
    }

    NavigationEvent failNav;
    failNav.tabId = tab.id;
    failNav.kind = NavigationEventKind::Failed;
    failNav.path = path;
    failNav.statusCode = statusCode;
    failNav.fromCache = false;
    failNav.errorMessage = errorMessage;
    failNav.isOffline = isSimulatedOffline();
    failNav.entryIndex = tab.historyIndex;
    failNav.entryKey = QStringLiteral("%1#%2").arg(path).arg(tab.historyIndex);
    notifyNavigation(failNav);
}

std::optional<RenderCommit> LocalVmlMockHost::commitCapturedStyleDiff(
    TabState& tab,
    const CapturedEvents& captured,
    bool forceEmit) {
    if (!tab.root.has_value()) {
        return std::nullopt;
    }

    QHash<NodeId, QStringList> nextStyles = tab.resolvedModifiersByNode;
    applyCapturedStyleCommits(tab.id, captured.commits, nextStyles);

    QStringList styleTable;
    QVector<RenderOp> styleOps;
    internStyleOpsFromMap(*tab.root, nextStyles, &tab.resolvedModifiersByNode, styleTable, styleOps);

    QVector<FontFaceDescriptor> existingFaces = tab.lastCommit.has_value()
        ? tab.lastCommit->fontFaces
        : tab.headFontFaces;
    const QVector<FontFaceDescriptor> mergedFaces = mergeFontFaces(existingFaces, captured.fontFaces);
    const bool fontFacesChanged = !tab.lastCommit.has_value() || (tab.lastCommit->fontFaces != mergedFaces);

    if (!forceEmit && styleOps.isEmpty() && !fontFacesChanged) {
        return std::nullopt;
    }

    tab.resolvedModifiersByNode = std::move(nextStyles);

    RenderCommit commit;
    commit.tabId = tab.id;
    commit.revision = ++tab.revision;
    commit.ops = std::move(styleOps);
    commit.styleTable = std::move(styleTable);
    commit.diagnostics = captured.diagnostics;
    commit.fontFaces = mergedFaces;
    commit.title = tab.title;
    commit.meta = tab.meta;

    tab.lastCommit = commit;
    notifyCommit(commit);
    return commit;
}

void LocalVmlMockHost::setConnectionStateLocked(ConnectionState nextState) {
    if (m_connectionState == nextState) {
        return;
    }
    m_connectionState = nextState;
    notifyConnectionState(nextState);
}

void LocalVmlMockHost::notifyCommit(const RenderCommit& commit) {
    QVector<CommitListener> listeners;
    {
        QMutexLocker locker(&m_mutex);
        listeners = m_commitListeners.values().toVector();
    }
    for (const auto& listener : listeners) {
        if (listener) {
            listener(commit);
        }
    }
    emit commitReady(commit);
}

void LocalVmlMockHost::notifyNavigation(const NavigationEvent& event) {
    QVector<NavigationListener> listeners;
    {
        QMutexLocker locker(&m_mutex);
        listeners = m_navigationListeners.values().toVector();
    }
    for (const auto& listener : listeners) {
        if (listener) {
            listener(event);
        }
    }
    emit navigationEvent(event);
}

void LocalVmlMockHost::notifyDialogRequest(const DialogRequest& request) {
    QVector<DialogListener> listeners;
    {
        QMutexLocker locker(&m_mutex);
        listeners = m_dialogListeners.values().toVector();
    }
    for (const auto& listener : listeners) {
        if (listener) {
            listener(request);
        }
    }
    emit dialogRequested(request);
}

void LocalVmlMockHost::notifyDialogResponse(
    const DialogResponse& response,
    DialogResponseHandler perRequestCallback) {
    if (perRequestCallback) {
        perRequestCallback(response);
    }
    QVector<DialogResponseHandler> listeners;
    {
        QMutexLocker locker(&m_mutex);
        listeners = m_dialogResponseListeners.values().toVector();
    }
    for (const auto& listener : listeners) {
        if (listener) {
            listener(response);
        }
    }
    emit dialogResponded(response);
}

void LocalVmlMockHost::simulateConnectionState(TabId tabId, ConnectionState state, const QString& reason) {
    bool changed = false;
    {
        QMutexLocker locker(&m_mutex);
        if (m_connectionState != state) {
            m_connectionState = state;
            changed = true;
        }
        auto it = m_tabs.find(tabId);
        if (it != m_tabs.end() && state != ConnectionState::Connected) {
            const QString curPath = it->historyIndex >= 0 && it->historyIndex < it->history.size()
                ? it->history[it->historyIndex]
                : QStringLiteral("/");
            LifecycleTemplateKind kind = LifecycleTemplateKind::Connecting;
            int code = 0;
            QString msg = reason;
            if (state == ConnectionState::Launch) {
                kind = LifecycleTemplateKind::Launch;
                if (msg.isEmpty()) msg = QStringLiteral("Initializing application...");
            } else if (state == ConnectionState::Connecting) {
                kind = LifecycleTemplateKind::Connecting;
                if (msg.isEmpty()) msg = QStringLiteral("Connecting to server...");
            } else if (state == ConnectionState::Disconnected) {
                kind = LifecycleTemplateKind::Disconnected;
                if (msg.isEmpty()) msg = QStringLiteral("Connection lost.");
            } else if (state == ConnectionState::Error) {
                kind = LifecycleTemplateKind::Error;
                code = 503;
                if (msg.isEmpty()) msg = QStringLiteral("Service temporarily unavailable.");
            }
            renderLifecycleFallbackIntoTab(it.value(), kind, curPath, code, msg);
        }
    }
    if (changed) {
        notifyConnectionState(state);
    }
}

void LocalVmlMockHost::notifyConnectionState(ConnectionState state) {
    QVector<ConnectionStateListener> listeners;
    {
        QMutexLocker locker(&m_mutex);
        listeners = m_connectionStateListeners.values().toVector();
    }
    for (const auto& listener : listeners) {
        if (listener) {
            listener(state);
        }
    }
    emit connectionStateChanged(state);
}

} // namespace fyre::bridge
