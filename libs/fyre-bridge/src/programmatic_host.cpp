#include "fyre/bridge/mock_host.h"

#include "crane_wire_codec.h"

#include <QMutexLocker>

#include <algorithm>
#include <cstring>

namespace fyre::bridge {

struct ProgrammaticCraneTrampoline {
    static void onEvent(
        void* ctx,
        uint32_t kind,
        crane_tab_id tabId,
        crane_bytes_t payload) {
        if (ctx == nullptr) {
            return;
        }
        static_cast<ProgrammaticMockHost*>(ctx)->onCraneEvent(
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
        const QString result = static_cast<ProgrammaticMockHost*>(ctx)->onCapabilityInvoke(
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
        const QString result = static_cast<ProgrammaticMockHost*>(ctx)->onNativeFunctionInvoke(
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

namespace {

RenderCommit fromWireCommit(const detail::WireRenderCommit& wc) {
    RenderCommit out;
    out.tabId = wc.tabId;
    out.revision = wc.sequence;
    out.timestampNs = wc.timestampNs;
    out.styleTable = wc.styleTable;
    out.ops.reserve(wc.ops.size());
    for (const auto& wop : wc.ops) {
        switch (wop.tag) {
        case detail::WireRenderOp::Tag::ResetDocument:
            out.ops.append(RenderOp::replaceRoot(detail::fromWireSubtreeNode(wop.subtree)));
            break;
        case detail::WireRenderOp::Tag::InsertSubtree:
            out.ops.append(RenderOp::insertChild(wop.parentId, detail::fromWireSubtreeNode(wop.subtree), -1));
            break;
        case detail::WireRenderOp::Tag::RemoveNode:
            out.ops.append(RenderOp::removeNode(wop.nodeId));
            break;
        case detail::WireRenderOp::Tag::SetAttribute:
            out.ops.append(RenderOp::setAttribute(wop.nodeId, wop.name, wop.value));
            break;
        case detail::WireRenderOp::Tag::RemoveAttribute:
            out.ops.append(RenderOp::removeAttribute(wop.nodeId, wop.name));
            break;
        case detail::WireRenderOp::Tag::SetText:
            out.ops.append(RenderOp::setText(wop.nodeId, wop.value));
            break;
        case detail::WireRenderOp::Tag::SetControlState:
            out.ops.append(RenderOp::setControlState(wop.nodeId, detail::fromWireControlState(wop.controlState)));
            break;
        case detail::WireRenderOp::Tag::SetFocus:
            out.ops.append(RenderOp::setFocus(wop.optionalNodeId));
            break;
        case detail::WireRenderOp::Tag::SetInteractionStates:
            out.ops.append(RenderOp::setInteractionStates(wop.nodeId, wop.interactionStates));
            break;
        case detail::WireRenderOp::Tag::ScrollTo:
            out.ops.append(RenderOp::scrollTo(wop.nodeId, wop.scrollX, wop.scrollY, wop.animated));
            break;
        case detail::WireRenderOp::Tag::ScrollIntoView:
            out.ops.append(RenderOp::scrollIntoView(
                wop.nodeId, static_cast<ScrollAnchor>(wop.scrollAnchor), wop.animated));
            break;
        case detail::WireRenderOp::Tag::SetResolvedStyles:
            out.ops.append(RenderOp::setResolvedStyles(wop.nodeId, wop.styleStatements));
            break;
        case detail::WireRenderOp::Tag::SetInternedStyles: {
            QVector<quint32> ids;
            ids.reserve(wop.styleIndices.size());
            for (uint32_t idx : wop.styleIndices) {
                ids.append(static_cast<quint32>(idx));
            }
            out.ops.append(RenderOp::setInternedStyles(wop.nodeId, std::move(ids)));
            break;
        }
        }
    }
    return out;
}

detail::WireRenderOp toWireOp(const RenderOp& op) {
    detail::WireRenderOp wop;
    op.visit([&](const auto& payload) {
        using T = std::decay_t<decltype(payload)>;
        if constexpr (std::is_same_v<T, ReplaceRootOp>) {
            wop.tag = detail::WireRenderOp::Tag::ResetDocument;
            wop.subtree = detail::toWireSubtreeNode(payload.root);
        } else if constexpr (std::is_same_v<T, CreateNodeOp>) {
            wop.tag = detail::WireRenderOp::Tag::InsertSubtree;
            wop.parentId = 0;
            wop.subtree = detail::toWireSubtreeNode(payload.node);
        } else if constexpr (std::is_same_v<T, InsertChildOp>) {
            wop.tag = detail::WireRenderOp::Tag::InsertSubtree;
            wop.parentId = payload.parentId;
            if (payload.node.has_value()) {
                wop.subtree = detail::toWireSubtreeNode(*payload.node);
            }
        } else if constexpr (std::is_same_v<T, RemoveNodeOp>) {
            wop.tag = detail::WireRenderOp::Tag::RemoveNode;
            wop.nodeId = payload.nodeId;
        } else if constexpr (std::is_same_v<T, SetAttributeOp>) {
            wop.tag = detail::WireRenderOp::Tag::SetAttribute;
            wop.nodeId = payload.nodeId;
            wop.name = payload.name;
            wop.value = payload.value;
        } else if constexpr (std::is_same_v<T, RemoveAttributeOp>) {
            wop.tag = detail::WireRenderOp::Tag::RemoveAttribute;
            wop.nodeId = payload.nodeId;
            wop.name = payload.name;
        } else if constexpr (std::is_same_v<T, SetTextOp>) {
            wop.tag = detail::WireRenderOp::Tag::SetText;
            wop.nodeId = payload.nodeId;
            wop.value = payload.text;
        } else if constexpr (std::is_same_v<T, SetInternedStylesOp>) {
            wop.tag = detail::WireRenderOp::Tag::SetInternedStyles;
            wop.nodeId = payload.nodeId;
            wop.styleIndices.reserve(payload.styleIds.size());
            for (quint32 sid : payload.styleIds) {
                wop.styleIndices.append(static_cast<uint32_t>(sid));
            }
        } else if constexpr (std::is_same_v<T, ClearStylesOp>) {
            wop.tag = detail::WireRenderOp::Tag::SetResolvedStyles;
            wop.nodeId = payload.nodeId;
            wop.styleStatements = std::nullopt;
        } else if constexpr (std::is_same_v<T, SetControlStateOp>) {
            wop.tag = detail::WireRenderOp::Tag::SetControlState;
            wop.nodeId = payload.nodeId;
            wop.controlState = detail::toWireControlState(payload.state);
        } else if constexpr (std::is_same_v<T, SetFocusOp>) {
            wop.tag = detail::WireRenderOp::Tag::SetFocus;
            wop.optionalNodeId = payload.nodeId;
        } else if constexpr (std::is_same_v<T, SetInteractionStatesOp>) {
            wop.tag = detail::WireRenderOp::Tag::SetInteractionStates;
            wop.nodeId = payload.nodeId;
            wop.interactionStates = payload.states;
        } else if constexpr (std::is_same_v<T, ScrollToOp>) {
            wop.tag = detail::WireRenderOp::Tag::ScrollTo;
            wop.nodeId = payload.nodeId;
            wop.scrollX = payload.x;
            wop.scrollY = payload.y;
            wop.animated = payload.animated;
        } else if constexpr (std::is_same_v<T, ScrollIntoViewOp>) {
            wop.tag = detail::WireRenderOp::Tag::ScrollIntoView;
            wop.nodeId = payload.nodeId;
            wop.scrollAnchor = static_cast<uint8_t>(payload.anchor);
            wop.animated = payload.animated;
        } else if constexpr (std::is_same_v<T, SetResolvedStylesOp>) {
            wop.tag = detail::WireRenderOp::Tag::SetResolvedStyles;
            wop.nodeId = payload.nodeId;
            wop.styleStatements = payload.statements;
        }
    });
    return wop;
}

} // namespace

ProgrammaticMockHost::ProgrammaticMockHost(ClientProfile initialProfile, QObject* parent)
    : FyreEngineHost(parent)
    , m_profile(std::move(initialProfile))
    , m_capabilities(DialectCapabilities::qtDefault()) {
    const QByteArray dialectUtf8 = QString(kDialectName).toUtf8();
    crane_mock_host_options_t opts{};
    opts.struct_size = sizeof(crane_mock_host_options_t);
    opts.mode = CRANE_HOST_MODE_PROGRAMMATIC;
    opts.dialect = detail::asCraneBytes(dialectUtf8);
    opts.on_event = &ProgrammaticCraneTrampoline::onEvent;
    opts.event_ctx = this;

    m_craneHost = crane_mock_host_create(&opts);
    if (m_craneHost != nullptr) {
        if (crane_mock_host_start(m_craneHost) == CRANE_MOCK_OK) {
            m_started = true;
        }
        crane_mock_host_set_capability_hook(
            m_craneHost,
            &ProgrammaticCraneTrampoline::onCapabilityInvoke,
            this,
            nullptr);
        crane_mock_host_set_native_function_hook(
            m_craneHost,
            &ProgrammaticCraneTrampoline::onNativeFunctionInvoke,
            this,
            nullptr);
        syncDialectCapabilities();
        setClientProfile(m_profile);
    }
}

ProgrammaticMockHost::~ProgrammaticMockHost() {
    if (m_craneHost != nullptr) {
        crane_mock_host_set_capability_hook(m_craneHost, nullptr, nullptr, nullptr);
        crane_mock_host_set_native_function_hook(m_craneHost, nullptr, nullptr, nullptr);
        crane_mock_host_set_delegate(m_craneHost, nullptr, nullptr);
        crane_mock_host_shutdown(m_craneHost);
        crane_mock_host_destroy(m_craneHost);
        m_craneHost = nullptr;
    }
}

bool ProgrammaticMockHost::start() {
    QMutexLocker locker(&m_mutex);
    if (m_craneHost == nullptr || m_shutdown) {
        return false;
    }
    if (m_started) {
        return true;
    }
    m_started = (crane_mock_host_start(m_craneHost) == CRANE_MOCK_OK);
    return m_started;
}

void ProgrammaticMockHost::shutdown() {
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

bool ProgrammaticMockHost::isStarted() const {
    QMutexLocker locker(&m_mutex);
    return m_started && !m_shutdown;
}

bool ProgrammaticMockHost::isShutdown() const {
    QMutexLocker locker(&m_mutex);
    return m_shutdown;
}

void ProgrammaticMockHost::onCraneEvent(
    uint32_t kind,
    TabId tabId,
    const uint8_t* ptr,
    size_t len) {
    if (ptr == nullptr || len == 0) {
        return;
    }
    detail::WireDecoder dec({ptr, len});
    if (kind == CRANE_EVENT_RENDER_COMMIT) {
        detail::WireRenderCommit wc;
        if (dec.readRenderCommit(wc)) {
            RenderCommit commit = fromWireCommit(wc);
            {
                QMutexLocker locker(&m_mutex);
                if (auto it = m_tabs.find(commit.tabId); it != m_tabs.end()) {
                    it->revision = commit.revision;
                    for (const auto& op : commit.ops) {
                        if (op.is<ReplaceRootOp>()) {
                            it->root = op.as<ReplaceRootOp>().root;
                        }
                    }
                    it->lastCommit = commit;
                }
            }
            notifyCommit(commit);
        }
    } else if (kind == CRANE_EVENT_NAVIGATION) {
        detail::WireNavigationEvent wn;
        if (dec.readNavigationEvent(wn)) {
            NavigationEvent ev;
            ev.tabId = wn.tabId;
            ev.kind = NavigationEventKind::Committed;
            ev.path = wn.url;
            ev.title = wn.title.value_or(QString{});
            ev.entryIndex = wn.entryIndex;
            ev.entryKey = wn.entryKey;
            ev.presentationHint = static_cast<PresentationHint>(wn.presentationHint);
            notifyNavigation(ev);
        }
    } else if (kind == CRANE_EVENT_NAVIGATION_FAILURE) {
        detail::WireNavigationFailure wf;
        if (dec.readNavigationFailure(wf)) {
            NavigationEvent ev;
            ev.tabId = wf.tabId;
            ev.kind = NavigationEventKind::Failed;
            ev.path = wf.url;
            ev.errorMessage = wf.message;
            ev.statusCode = wf.statusCode.value_or(0);
            ev.isOffline = wf.isOffline;
            notifyNavigation(ev);
        }
    } else if (kind == CRANE_EVENT_DIALOG_REQUEST) {
        detail::WireDialogRequest wr;
        if (dec.readDialogRequest(wr)) {
            DialogRequest req;
            req.requestId = wr.id;
            req.tabId = wr.tabId;
            req.kind = static_cast<DialogKind>(wr.kind);
            req.message = wr.message;
            req.defaultText = wr.defaultText;
            {
                QMutexLocker locker(&m_mutex);
                m_pendingDialogs.insert(req.requestId, req);
            }
            notifyDialogRequest(req);
        }
    } else if (kind == CRANE_EVENT_CONSOLE) {
        detail::WireConsoleMessage cm;
        if (dec.readConsoleMessage(cm)) {
            emit consoleMessage(cm.level, cm.message);
        }
    } else if (kind == CRANE_EVENT_CONNECTION_STATE) {
        detail::WireConnectionState cs;
        if (dec.readConnectionState(cs)) {
            ConnectionState mapped = ConnectionState::Connected;
            switch (cs.tag) {
            case 0u: mapped = ConnectionState::Launch; break;
            case 1u: mapped = ConnectionState::Connecting; break;
            case 2u: mapped = ConnectionState::Connected; break;
            case 3u: mapped = ConnectionState::Disconnected; break;
            case 4u: mapped = ConnectionState::Error; break;
            default: break;
            }
            {
                QMutexLocker locker(&m_mutex);
                m_connectionState = mapped;
            }
            notifyConnectionState(mapped);
            Q_UNUSED(tabId);
        }
    } else if (kind == CRANE_EVENT_FONT_FACE) {
        detail::WireFontFacePayload ff;
        if (dec.readFontFacePayload(ff)) {
            emit fontFaceReceived(detail::fromWireFontFace(ff));
        }
    }
}

QString ProgrammaticMockHost::onCapabilityInvoke(
    const QString& capId,
    const QString& method,
    const QString& payloadJson) {
    CapabilityInvokeHandler hookCopy;
    {
        QMutexLocker locker(&m_mutex);
        hookCopy = m_capabilityHook;
    }
    return hookCopy ? hookCopy(capId, method, payloadJson) : QString{};
}

QString ProgrammaticMockHost::onNativeFunctionInvoke(
    TabId tabId,
    NodeId nodeId,
    const QString& fnName,
    const QString& argJson) {
    NativeFunctionHandler hookCopy;
    {
        QMutexLocker locker(&m_mutex);
        hookCopy = m_nativeFunctionHook;
    }
    return hookCopy ? hookCopy(tabId, nodeId, fnName, argJson) : QString{};
}

std::optional<RenderCommit> ProgrammaticMockHost::loadVml(
    TabId tabId,
    const QString& url,
    const QString& vml,
    PresentationHint hint) {
    if (m_craneHost == nullptr) {
        return std::nullopt;
    }
    const QByteArray urlUtf8 = url.toUtf8();
    const QByteArray vmlUtf8 = detail::normalizeVmlInlineStyleAttrCalls(vml).toUtf8();
    detail::OwnedCraneBytes commitWire;
    const crane_mock_status st = crane_mock_host_load_vml_ex(
        m_craneHost,
        tabId,
        detail::asCraneBytes(urlUtf8),
        detail::asCraneBytes(vmlUtf8),
        static_cast<uint8_t>(hint),
        commitWire.outPtr());
    if (st != CRANE_MOCK_OK || commitWire.empty()) {
        return std::nullopt;
    }
    {
        QMutexLocker locker(&m_mutex);
        if (auto it = m_tabs.find(tabId); it != m_tabs.end()) {
            it->history.append(url);
            it->historyIndex = static_cast<int>(it->history.size()) - 1;
        }
    }
    detail::WireDecoder dec(commitWire.view());
    detail::WireRenderCommit wc;
    if (!dec.readRenderCommit(wc)) {
        return std::nullopt;
    }
    return fromWireCommit(wc);
}

NodeId ProgrammaticMockHost::allocateNodeIds(TabId tabId, quint64 count) {
    if (m_craneHost == nullptr || count == 0) {
        return kInvalidNodeId;
    }
    crane_node_id baseId = 0;
    if (crane_mock_host_allocate_node_ids(m_craneHost, tabId, count, &baseId) != CRANE_MOCK_OK) {
        return kInvalidNodeId;
    }
    return static_cast<NodeId>(baseId);
}

void ProgrammaticMockHost::emitCommit(const RenderCommit& commit) {
    {
        QMutexLocker locker(&m_mutex);
        if (auto it = m_tabs.find(commit.tabId); it != m_tabs.end()) {
            it->revision = commit.revision;
            for (const auto& op : commit.ops) {
                if (op.is<ReplaceRootOp>()) {
                    it->root = op.as<ReplaceRootOp>().root;
                }
            }
            it->lastCommit = commit;
        }
    }
    notifyCommit(commit);
}

std::optional<RenderCommit> ProgrammaticMockHost::emitOps(TabId tabId, const QVector<RenderOp>& ops) {
    return emitOpsWithSequence(tabId, ops, std::nullopt);
}

std::optional<RenderCommit> ProgrammaticMockHost::emitOpsWithSequence(
    TabId tabId,
    const QVector<RenderOp>& ops,
    std::optional<quint64> explicitSequence) {
    if (m_craneHost == nullptr) {
        return std::nullopt;
    }
    detail::WireEncoder enc;
    enc.writeU32(static_cast<uint32_t>(ops.size()));
    for (const auto& op : ops) {
        enc.writeRenderOp(toWireOp(op));
    }
    detail::OwnedCraneBytes commitWire;
    const crane_mock_status st = crane_mock_host_emit_ops(
        m_craneHost,
        tabId,
        enc.view(),
        explicitSequence.has_value(),
        explicitSequence.value_or(0),
        commitWire.outPtr());
    if (st != CRANE_MOCK_OK) {
        return std::nullopt;
    }
    if (!commitWire.empty()) {
        detail::WireDecoder dec(commitWire.view());
        detail::WireRenderCommit wc;
        if (dec.readRenderCommit(wc)) {
            return fromWireCommit(wc);
        }
    }
    return lastCommit(tabId);
}

void ProgrammaticMockHost::emitNavigation(const NavigationEvent& event) {
    if (m_craneHost != nullptr) {
        detail::WireNavigationEvent wn;
        wn.tabId = event.tabId;
        wn.kind = 0u;
        wn.url = event.path;
        wn.title = event.title.isEmpty() ? std::nullopt : std::optional<QString>(event.title);
        wn.entryIndex = event.entryIndex;
        wn.entryKey = event.entryKey;
        wn.presentationHint = static_cast<uint8_t>(event.presentationHint);
        detail::WireEncoder enc;
        enc.writeNavigationEvent(wn);
        crane_mock_host_emit_navigation(m_craneHost, enc.view());
    } else {
        notifyNavigation(event);
    }
}

void ProgrammaticMockHost::emitNavigationFailure(
    TabId tabId,
    const QString& url,
    const QString& message,
    std::optional<int> statusCode,
    bool isOffline) {
    if (m_craneHost != nullptr) {
        detail::WireNavigationFailure wf;
        wf.tabId = tabId;
        wf.url = url;
        wf.message = message;
        wf.statusCode = statusCode.has_value() ? std::optional<int32_t>(*statusCode) : std::nullopt;
        wf.isOffline = isOffline;
        detail::WireEncoder enc;
        enc.writeNavigationFailure(wf);
        crane_mock_host_emit_navigation_failure(m_craneHost, tabId, enc.view());
    }
}

quint64 ProgrammaticMockHost::emitDialog(
    TabId tabId,
    DialogKind kind,
    const QString& title,
    const QString& message,
    const QString& defaultText,
    const QString& confirmLabel,
    const QString& cancelLabel) {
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
        m_pendingDialogs.insert(req.requestId, req);
    }
    notifyDialogRequest(req);
    return req.requestId;
}

void ProgrammaticMockHost::emitConsole(quint8 level, const QString& message) {
    if (m_craneHost != nullptr) {
        const QByteArray utf8 = message.toUtf8();
        crane_mock_host_emit_console(m_craneHost, level, detail::asCraneBytes(utf8));
    } else {
        emit consoleMessage(level, message);
    }
}

void ProgrammaticMockHost::emitFontFace(const FontFaceDescriptor& fontFace) {
    if (m_craneHost != nullptr) {
        detail::WireFontFacePayload ff;
        ff.family = fontFace.family;
        if (!fontFace.src.isEmpty()) {
            ff.sourceUrl = fontFace.src;
        }
        ff.weight = static_cast<uint16_t>(fontFace.weight.toUShort() ? fontFace.weight.toUShort() : 400);
        ff.data = fontFace.inlineData;
        ff.fileExtension = fontFace.fileExtension;
        detail::WireEncoder enc;
        enc.writeFontFacePayload(ff);
        crane_mock_host_emit_font_face(m_craneHost, enc.view());
    } else {
        emit fontFaceReceived(fontFace);
    }
}

void ProgrammaticMockHost::simulateConnectionState(
    TabId tabId,
    ConnectionState state,
    const QString& reason) {
    if (m_craneHost != nullptr) {
        detail::WireConnectionState cs;
        switch (state) {
        case ConnectionState::Launch: cs.tag = 0u; break;
        case ConnectionState::Connecting: cs.tag = 1u; break;
        case ConnectionState::Connected: cs.tag = 2u; break;
        case ConnectionState::Disconnected:
            cs.tag = 3u;
            if (!reason.isEmpty()) {
                cs.reason = reason;
            }
            break;
        case ConnectionState::Error:
            cs.tag = 4u;
            cs.failure.tabId = tabId;
            cs.failure.message = reason;
            break;
        }
        detail::WireEncoder enc;
        enc.writeConnectionState(cs);
        crane_mock_host_simulate_connection_state(m_craneHost, tabId, enc.view());
    } else {
        {
            QMutexLocker locker(&m_mutex);
            m_connectionState = state;
        }
        notifyConnectionState(state);
    }
}

QVector<InputEvent> ProgrammaticMockHost::recordedInputs() const {
    QMutexLocker locker(&m_mutex);
    return m_recordedInputs;
}

QVector<DialogResponse> ProgrammaticMockHost::recordedDialogResponses() const {
    QMutexLocker locker(&m_mutex);
    return m_recordedDialogResponses;
}

QVector<MemoryPressureLevel> ProgrammaticMockHost::recordedMemoryPressure() const {
    QMutexLocker locker(&m_mutex);
    return m_recordedMemoryPressure;
}

QVector<ReachabilityState> ProgrammaticMockHost::recordedReachability() const {
    QMutexLocker locker(&m_mutex);
    return m_recordedReachability;
}

int ProgrammaticMockHost::resyncRequestCount() const {
    QMutexLocker locker(&m_mutex);
    return m_resyncRequestCount;
}

int ProgrammaticMockHost::flushStorageCount() const {
    QMutexLocker locker(&m_mutex);
    return m_flushStorageCount;
}

TabId ProgrammaticMockHost::createTab(const QString& initialPath) {
    QMutexLocker locker(&m_mutex);
    if (m_craneHost == nullptr) {
        return kInvalidTabId;
    }
    const QByteArray urlUtf8 = initialPath.toUtf8();
    crane_tab_id tabId = 0;
    if (crane_mock_host_create_tab(m_craneHost, detail::asCraneBytes(urlUtf8), &tabId) != CRANE_MOCK_OK) {
        return kInvalidTabId;
    }
    TabState st;
    st.id = static_cast<TabId>(tabId);
    if (!initialPath.isEmpty()) {
        st.history.append(initialPath);
        st.historyIndex = 0;
    }
    m_tabs.insert(st.id, std::move(st));
    return static_cast<TabId>(tabId);
}

void ProgrammaticMockHost::closeTab(TabId tabId) {
    QMutexLocker locker(&m_mutex);
    if (m_craneHost != nullptr) {
        crane_mock_host_close_tab(m_craneHost, tabId);
    }
    m_tabs.remove(tabId);
}

bool ProgrammaticMockHost::hasTab(TabId tabId) const {
    QMutexLocker locker(&m_mutex);
    return m_tabs.contains(tabId);
}

QVector<TabId> ProgrammaticMockHost::openTabIds() const {
    QMutexLocker locker(&m_mutex);
    QVector<TabId> ids = m_tabs.keys().toVector();
    std::sort(ids.begin(), ids.end());
    return ids;
}

bool ProgrammaticMockHost::navigate(TabId tabId, const QString& path) {
    QMutexLocker locker(&m_mutex);
    auto it = m_tabs.find(tabId);
    if (it == m_tabs.end() || m_craneHost == nullptr) {
        return false;
    }
    if (it->historyIndex >= 0 && it->historyIndex + 1 < it->history.size()) {
        it->history.resize(it->historyIndex + 1);
    }
    it->history.append(path);
    it->historyIndex = static_cast<int>(it->history.size()) - 1;
    const QByteArray utf8 = path.toUtf8();
    crane_mock_host_navigate(m_craneHost, tabId, detail::asCraneBytes(utf8));
    return true;
}

bool ProgrammaticMockHost::goBack(TabId tabId) { return goHistory(tabId, -1); }
bool ProgrammaticMockHost::goForward(TabId tabId) { return goHistory(tabId, 1); }

bool ProgrammaticMockHost::goHistory(TabId tabId, qint64 delta) {
    QMutexLocker locker(&m_mutex);
    auto it = m_tabs.find(tabId);
    if (it == m_tabs.end() || it->history.isEmpty() || it->historyIndex < 0) {
        return false;
    }
    const qint64 nextIdx = static_cast<qint64>(it->historyIndex) + delta;
    if (nextIdx < 0 || nextIdx >= static_cast<qint64>(it->history.size())) {
        return false;
    }
    it->historyIndex = static_cast<int>(nextIdx);
    if (m_craneHost != nullptr) {
        crane_mock_host_go_history(m_craneHost, tabId, delta);
    }
    return true;
}

bool ProgrammaticMockHost::reload(TabId tabId) {
    QMutexLocker locker(&m_mutex);
    if (!m_tabs.contains(tabId) || m_craneHost == nullptr) {
        return false;
    }
    crane_mock_host_reload(m_craneHost, tabId);
    return true;
}

bool ProgrammaticMockHost::popToRoot(TabId tabId) {
    QMutexLocker locker(&m_mutex);
    auto it = m_tabs.find(tabId);
    if (it == m_tabs.end() || it->history.isEmpty()) {
        return false;
    }
    const QString root = it->history.first();
    it->history = QStringList{root};
    it->historyIndex = 0;
    return true;
}

bool ProgrammaticMockHost::requestResync(TabId tabId) {
    QMutexLocker locker(&m_mutex);
    ++m_resyncRequestCount;
    if (!m_tabs.contains(tabId) || m_craneHost == nullptr) {
        return false;
    }
    crane_mock_host_request_resync(m_craneHost, tabId);
    return true;
}

bool ProgrammaticMockHost::canGoBack(TabId tabId) const {
    QMutexLocker locker(&m_mutex);
    const auto it = m_tabs.constFind(tabId);
    return it != m_tabs.cend() && it->historyIndex > 0;
}

bool ProgrammaticMockHost::canGoForward(TabId tabId) const {
    QMutexLocker locker(&m_mutex);
    const auto it = m_tabs.constFind(tabId);
    return it != m_tabs.cend() && it->historyIndex >= 0 && it->historyIndex + 1 < it->history.size();
}

QString ProgrammaticMockHost::currentPath(TabId tabId) const {
    QMutexLocker locker(&m_mutex);
    const auto it = m_tabs.constFind(tabId);
    if (it == m_tabs.cend() || it->historyIndex < 0 || it->historyIndex >= it->history.size()) {
        return {};
    }
    return it->history[it->historyIndex];
}

QStringList ProgrammaticMockHost::historyEntries(TabId tabId) const {
    QMutexLocker locker(&m_mutex);
    const auto it = m_tabs.constFind(tabId);
    return it != m_tabs.cend() ? it->history : QStringList{};
}

int ProgrammaticMockHost::historyIndex(TabId tabId) const {
    QMutexLocker locker(&m_mutex);
    const auto it = m_tabs.constFind(tabId);
    return it != m_tabs.cend() ? it->historyIndex : -1;
}

std::optional<SubtreeNode> ProgrammaticMockHost::nodeSnapshot(TabId tabId) const {
    QMutexLocker locker(&m_mutex);
    const auto it = m_tabs.constFind(tabId);
    return it != m_tabs.cend() ? it->root : std::nullopt;
}

std::optional<RenderCommit> ProgrammaticMockHost::lastCommit(TabId tabId) const {
    QMutexLocker locker(&m_mutex);
    const auto it = m_tabs.constFind(tabId);
    return it != m_tabs.cend() ? it->lastCommit : std::nullopt;
}

std::optional<LifecycleTemplate> ProgrammaticMockHost::lastLifecycleTemplate(TabId tabId) const {
    QMutexLocker locker(&m_mutex);
    const auto it = m_tabs.constFind(tabId);
    return it != m_tabs.cend() ? it->lastLifecycleTemplate : std::nullopt;
}

std::optional<RenderCommit> ProgrammaticMockHost::setFocusedNode(TabId tabId, std::optional<NodeId> nodeId) {
    dispatchInputEvent(InputEvent::focusChanged(tabId, nodeId.value_or(kInvalidNodeId), nodeId.has_value()));
    return std::nullopt;
}

std::optional<RenderCommit> ProgrammaticMockHost::setHoveredNode(TabId tabId, NodeId nodeId, bool hovered) {
    dispatchInputEvent(InputEvent::hoverEvent(tabId, nodeId, hovered));
    return std::nullopt;
}

std::optional<RenderCommit> ProgrammaticMockHost::setActiveNode(TabId tabId, NodeId nodeId, bool active) {
    Q_UNUSED(tabId);
    Q_UNUSED(nodeId);
    Q_UNUSED(active);
    return std::nullopt;
}

void ProgrammaticMockHost::setInputHandler(InputEventHandler handler) {
    QMutexLocker locker(&m_mutex);
    m_inputHandler = std::move(handler);
}

void ProgrammaticMockHost::dispatchInputEvent(const InputEvent& event) {
    InputEventHandler handlerCopy;
    {
        QMutexLocker locker(&m_mutex);
        m_recordedInputs.append(event);
        handlerCopy = m_inputHandler;
        if (m_craneHost != nullptr && m_tabs.contains(event.tabId)) {
            detail::WireEncoder enc;
            enc.writeInputEvent(detail::toWireInputEvent(event));
            crane_mock_host_dispatch_input(m_craneHost, event.tabId, enc.view());
        }
    }
    if (handlerCopy) {
        handlerCopy(event);
    }
}

bool ProgrammaticMockHost::respondDialog(const DialogResponse& response) {
    DialogResponse normalized = response;
    {
        QMutexLocker locker(&m_mutex);
        const auto it = m_pendingDialogs.find(response.requestId);
        if (it == m_pendingDialogs.end()) {
            return false;
        }
        if (normalized.tabId == kInvalidTabId) {
            normalized.tabId = it->tabId;
        }
        m_pendingDialogs.erase(it);
        m_recordedDialogResponses.append(normalized);
        if (m_craneHost != nullptr) {
            detail::WireDialogResponse wr;
            wr.accepted = normalized.accepted;
            wr.text = normalized.inputText;
            detail::WireEncoder enc;
            enc.writeDialogResponse(wr);
            crane_mock_host_respond_dialog(m_craneHost, normalized.requestId, enc.view());
        }
    }
    notifyDialogResponse(normalized);
    return true;
}

QVector<DialogRequest> ProgrammaticMockHost::pendingDialogs(TabId tabId) const {
    QMutexLocker locker(&m_mutex);
    QVector<DialogRequest> out;
    for (auto it = m_pendingDialogs.cbegin(); it != m_pendingDialogs.cend(); ++it) {
        if (tabId == kInvalidTabId || it->tabId == tabId) {
            out.append(it.value());
        }
    }
    std::sort(out.begin(), out.end(), [](const DialogRequest& a, const DialogRequest& b) {
        return a.requestId < b.requestId;
    });
    return out;
}

ClientProfile ProgrammaticMockHost::clientProfile() const {
    QMutexLocker locker(&m_mutex);
    return m_profile;
}

void ProgrammaticMockHost::setClientProfile(const ClientProfile& profile) {
    QMutexLocker locker(&m_mutex);
    m_profile = profile;
    if (m_craneHost != nullptr) {
        detail::WireEncoder enc;
        enc.writeClientProfile(detail::toWireClientProfile(profile));
        crane_mock_host_set_client_profile(m_craneHost, enc.view());
    }
}

QVector<RenderCommit> ProgrammaticMockHost::syncClientProfile(const ClientProfile& newProfile) {
    setClientProfile(newProfile);
    return {};
}

void ProgrammaticMockHost::setViewport(TabId tabId, const ViewportMetrics& metrics) {
    QMutexLocker locker(&m_mutex);
    m_geometry.updateViewport(metrics);
    if (m_craneHost != nullptr) {
        crane_mock_host_set_viewport(
            m_craneHost, tabId, {metrics.width, metrics.height, metrics.scaleFactor, metrics.refreshRateHz});
    }
}

void ProgrammaticMockHost::setCssEnv(TabId tabId, const CssEnv& env) {
    QMutexLocker locker(&m_mutex);
    if (m_craneHost != nullptr) {
        detail::WireEncoder enc;
        enc.writeCssEnv(detail::toWireCssEnv(env));
        crane_mock_host_set_css_env(m_craneHost, tabId, enc.view());
    }
}

void ProgrammaticMockHost::setPreferences(const UserPreferences& prefs) {
    QMutexLocker locker(&m_mutex);
    if (m_craneHost != nullptr) {
        detail::WireEncoder enc;
        enc.writeUserPreferences(detail::toWireUserPreferences(prefs));
        crane_mock_host_set_preferences(m_craneHost, enc.view());
    }
}

void ProgrammaticMockHost::setVisibility(TabId tabId, bool visible) {
    QMutexLocker locker(&m_mutex);
    if (m_craneHost != nullptr) {
        crane_mock_host_set_visibility(m_craneHost, tabId, visible);
    }
}

void ProgrammaticMockHost::setNetworkReachability(const ReachabilityState& state) {
    QMutexLocker locker(&m_mutex);
    m_recordedReachability.append(state);
    if (m_craneHost != nullptr) {
        detail::WireEncoder enc;
        enc.writeReachabilityState(detail::toWireReachabilityState(state));
        crane_mock_host_set_network_reachability(m_craneHost, enc.view());
    }
}

void ProgrammaticMockHost::notifyLayoutUpdated(TabId tabId) {
    QMutexLocker locker(&m_mutex);
    if (m_craneHost != nullptr) {
        crane_mock_host_notify_layout_updated(m_craneHost, tabId);
    }
}

void ProgrammaticMockHost::notifyMemoryPressure(MemoryPressureLevel level) {
    QMutexLocker locker(&m_mutex);
    m_recordedMemoryPressure.append(level);
    if (m_craneHost != nullptr) {
        crane_mock_host_notify_memory_pressure(m_craneHost, static_cast<uint8_t>(level));
    }
}

void ProgrammaticMockHost::flushStorage() {
    QMutexLocker locker(&m_mutex);
    ++m_flushStorageCount;
    if (m_lifecycleTemplates.isDiskPersistenceEnabled()) {
        (void)m_lifecycleTemplates.flushToDisk();
    }
    if (m_craneHost != nullptr) {
        crane_mock_host_flush_storage(m_craneHost);
    }
}

bool ProgrammaticMockHost::registerDialectManifest(const DialectManifest& manifest) {
    QMutexLocker locker(&m_mutex);
    if (m_craneHost == nullptr) {
        return false;
    }
    detail::WireEncoder enc;
    enc.writeDialectManifest(detail::toWireDialectManifest(manifest));
    return crane_mock_host_register_dialect_manifest(m_craneHost, enc.view()) == CRANE_MOCK_OK;
}

std::optional<DialectManifest> ProgrammaticMockHost::queryDialectManifest() const {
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

QString ProgrammaticMockHost::dialectManifestToJson(const DialectManifest& manifest) const {
    detail::WireEncoder enc;
    enc.writeDialectManifest(detail::toWireDialectManifest(manifest));
    detail::OwnedCraneBytes out;
    if (crane_wire_to_json(CRANE_WIRE_KIND_DIALECT_MANIFEST, enc.view(), out.outPtr()) != CRANE_MOCK_OK) {
        return {};
    }
    return out.toQString();
}

void ProgrammaticMockHost::registerCapabilityId(const QString& capabilityId) {
    QMutexLocker locker(&m_mutex);
    if (m_craneHost != nullptr) {
        const QByteArray utf8 = capabilityId.toUtf8();
        crane_mock_host_register_capability_id(m_craneHost, detail::asCraneBytes(utf8));
    }
}

void ProgrammaticMockHost::unregisterCapabilityId(const QString& capabilityId) {
    QMutexLocker locker(&m_mutex);
    if (m_craneHost != nullptr) {
        const QByteArray utf8 = capabilityId.toUtf8();
        crane_mock_host_unregister_capability_id(m_craneHost, detail::asCraneBytes(utf8));
    }
}

QStringList ProgrammaticMockHost::registeredCapabilityIds() const {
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
    return dec.readStrList(ids) ? ids : QStringList{};
}

void ProgrammaticMockHost::setCapabilityHook(CapabilityInvokeHandler handler) {
    QMutexLocker locker(&m_mutex);
    m_capabilityHook = std::move(handler);
}

std::optional<QString> ProgrammaticMockHost::invokeCapability(
    const QString& capabilityId,
    const QString& method,
    const QString& payloadJson) {
    if (m_craneHost == nullptr) {
        return std::nullopt;
    }
    const QByteArray c = capabilityId.toUtf8();
    const QByteArray m = method.toUtf8();
    const QByteArray p = payloadJson.toUtf8();
    detail::OwnedCraneBytes res;
    if (crane_mock_host_invoke_capability(
            m_craneHost, detail::asCraneBytes(c), detail::asCraneBytes(m), detail::asCraneBytes(p), res.outPtr())
        != CRANE_MOCK_OK) {
        return std::nullopt;
    }
    return res.toQString();
}

void ProgrammaticMockHost::setNativeFunctionHook(NativeFunctionHandler handler) {
    QMutexLocker locker(&m_mutex);
    m_nativeFunctionHook = std::move(handler);
}

std::optional<QString> ProgrammaticMockHost::invokeNativeFunction(
    TabId tabId,
    NodeId nodeId,
    const QString& functionName,
    const QString& argumentJson) {
    if (m_craneHost == nullptr) {
        return std::nullopt;
    }
    const QByteArray fn = functionName.toUtf8();
    const QByteArray arg = argumentJson.toUtf8();
    detail::OwnedCraneBytes res;
    if (crane_mock_host_invoke_native_function(
            m_craneHost, tabId, nodeId, detail::asCraneBytes(fn), detail::asCraneBytes(arg), res.outPtr())
        != CRANE_MOCK_OK) {
        return std::nullopt;
    }
    return res.toQString();
}

std::optional<DevToolsInfo> ProgrammaticMockHost::startDevTools(const DevToolsOptions& options) {
    QMutexLocker locker(&m_mutex);
    if (m_craneHost == nullptr) {
        return std::nullopt;
    }
    detail::WireEncoder enc;
    enc.writeDevToolsOptions(detail::toWireDevToolsOptions(options));
    detail::OwnedCraneBytes out;
    if (crane_mock_host_start_devtools(m_craneHost, enc.view(), out.outPtr()) != CRANE_MOCK_OK || out.empty()) {
        return std::nullopt;
    }
    detail::WireDecoder dec(out.view());
    detail::WireDevToolsInfo wire;
    return dec.readDevToolsInfo(wire) ? std::optional<DevToolsInfo>(detail::fromWireDevToolsInfo(wire)) : std::nullopt;
}

void ProgrammaticMockHost::stopDevTools() {
    QMutexLocker locker(&m_mutex);
    if (m_craneHost != nullptr) {
        crane_mock_host_stop_devtools(m_craneHost);
    }
}

std::optional<DevToolsInfo> ProgrammaticMockHost::queryDevToolsInfo() const {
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
    return dec.readDevToolsInfo(wire) ? std::optional<DevToolsInfo>(detail::fromWireDevToolsInfo(wire)) : std::nullopt;
}

ConnectionState ProgrammaticMockHost::connectionState() const {
    QMutexLocker locker(&m_mutex);
    return m_connectionState;
}

void ProgrammaticMockHost::syncDialectCapabilities() {
    QMutexLocker locker(&m_mutex);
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

quint64 ProgrammaticMockHost::addCommitListener(CommitListener listener) {
    QMutexLocker locker(&m_mutex);
    const quint64 token = m_nextListenerToken++;
    m_commitListeners.insert(token, std::move(listener));
    return token;
}

void ProgrammaticMockHost::removeCommitListener(quint64 token) {
    QMutexLocker locker(&m_mutex);
    m_commitListeners.remove(token);
}

quint64 ProgrammaticMockHost::addNavigationListener(NavigationListener listener) {
    QMutexLocker locker(&m_mutex);
    const quint64 token = m_nextListenerToken++;
    m_navigationListeners.insert(token, std::move(listener));
    return token;
}

void ProgrammaticMockHost::removeNavigationListener(quint64 token) {
    QMutexLocker locker(&m_mutex);
    m_navigationListeners.remove(token);
}

quint64 ProgrammaticMockHost::addDialogListener(DialogListener listener) {
    QMutexLocker locker(&m_mutex);
    const quint64 token = m_nextListenerToken++;
    m_dialogListeners.insert(token, std::move(listener));
    return token;
}

void ProgrammaticMockHost::removeDialogListener(quint64 token) {
    QMutexLocker locker(&m_mutex);
    m_dialogListeners.remove(token);
}

quint64 ProgrammaticMockHost::addDialogResponseListener(DialogResponseHandler listener) {
    QMutexLocker locker(&m_mutex);
    const quint64 token = m_nextListenerToken++;
    m_dialogResponseListeners.insert(token, std::move(listener));
    return token;
}

void ProgrammaticMockHost::removeDialogResponseListener(quint64 token) {
    QMutexLocker locker(&m_mutex);
    m_dialogResponseListeners.remove(token);
}

quint64 ProgrammaticMockHost::addConnectionStateListener(ConnectionStateListener listener) {
    QMutexLocker locker(&m_mutex);
    const quint64 token = m_nextListenerToken++;
    m_connectionStateListeners.insert(token, std::move(listener));
    return token;
}

void ProgrammaticMockHost::removeConnectionStateListener(quint64 token) {
    QMutexLocker locker(&m_mutex);
    m_connectionStateListeners.remove(token);
}

void ProgrammaticMockHost::notifyCommit(const RenderCommit& commit) {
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

void ProgrammaticMockHost::notifyNavigation(const NavigationEvent& event) {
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

void ProgrammaticMockHost::notifyDialogRequest(const DialogRequest& request) {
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

void ProgrammaticMockHost::notifyDialogResponse(const DialogResponse& response) {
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

void ProgrammaticMockHost::notifyConnectionState(ConnectionState state) {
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
