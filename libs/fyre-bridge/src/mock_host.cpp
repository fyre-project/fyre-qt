#include "fyre/bridge/mock_host.h"

#include <QMutexLocker>

#include <algorithm>

namespace fyre::bridge {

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
    : QObject(parent)
    , m_profile(std::move(initialProfile))
    , m_capabilities(DialectCapabilities::qtDefault()) {}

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
    m_stylesheets.insert(path, RegisteredStylesheet{contentType, body});
}

void LocalVmlMockHost::unregisterStylesheet(const QString& path) {
    QMutexLocker locker(&m_mutex);
    m_stylesheets.remove(path);
}

void LocalVmlMockHost::setSimulatedOffline(bool offline) {
    QMutexLocker locker(&m_mutex);
    m_simulatedOffline = offline;
    setConnectionStateLocked(offline ? ConnectionState::Disconnected : ConnectionState::Connected);
}

bool LocalVmlMockHost::isSimulatedOffline() const {
    QMutexLocker locker(&m_mutex);
    return m_simulatedOffline;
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

ClientProfile LocalVmlMockHost::clientProfile() const {
    QMutexLocker locker(&m_mutex);
    return m_profile;
}

void LocalVmlMockHost::setClientProfile(const ClientProfile& profile) {
    QMutexLocker locker(&m_mutex);
    m_profile = profile;
}

QVector<RenderCommit> LocalVmlMockHost::syncClientProfile(const ClientProfile& newProfile) {
    QVector<RenderCommit> emitted;
    {
        QMutexLocker locker(&m_mutex);
        m_profile = newProfile;

        QVector<TabId> tabIds = m_tabs.keys().toVector();
        std::sort(tabIds.begin(), tabIds.end());

        for (TabId tabId : tabIds) {
            auto it = m_tabs.find(tabId);
            if (it == m_tabs.end() || !it->root.has_value()) {
                continue;
            }
            if (auto commit = restyleTab(it.value(), false); commit.has_value()) {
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
        tabId = m_nextTabId++;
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

bool LocalVmlMockHost::navigate(TabId tabId, const QString& path) {
    QMutexLocker locker(&m_mutex);
    auto it = m_tabs.find(tabId);
    if (it == m_tabs.end()) {
        return false;
    }

    TabState& tab = it.value();
    if (tab.historyIndex >= 0 && tab.historyIndex + 1 < tab.history.size()) {
        tab.history.resize(tab.historyIndex + 1);
    }
    tab.history.append(path);
    tab.historyIndex = static_cast<int>(tab.history.size()) - 1;

    return loadPathIntoTab(tabId, path);
}

bool LocalVmlMockHost::goBack(TabId tabId) {
    QMutexLocker locker(&m_mutex);
    auto it = m_tabs.find(tabId);
    if (it == m_tabs.end() || it->historyIndex <= 0) {
        return false;
    }
    --it->historyIndex;
    const QString targetPath = it->history[it->historyIndex];
    return loadPathIntoTab(tabId, targetPath);
}

bool LocalVmlMockHost::goForward(TabId tabId) {
    QMutexLocker locker(&m_mutex);
    auto it = m_tabs.find(tabId);
    if (it == m_tabs.end() || it->historyIndex < 0 || it->historyIndex + 1 >= it->history.size()) {
        return false;
    }
    ++it->historyIndex;
    const QString targetPath = it->history[it->historyIndex];
    return loadPathIntoTab(tabId, targetPath);
}

bool LocalVmlMockHost::reload(TabId tabId) {
    QMutexLocker locker(&m_mutex);
    auto it = m_tabs.find(tabId);
    if (it == m_tabs.end() || it->historyIndex < 0 || it->historyIndex >= it->history.size()) {
        return false;
    }
    const QString targetPath = it->history[it->historyIndex];
    return loadPathIntoTab(tabId, targetPath);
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
    return loadPathIntoTab(tabId, rootPath);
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
    RenderCommit committed;
    {
        QMutexLocker locker(&m_mutex);
        auto it = m_tabs.find(tabId);
        if (it == m_tabs.end()) {
            return std::nullopt;
        }
        TabState& tab = it.value();

        // Clone live DOM state so validation & application are strictly atomic.
        std::optional<SubtreeNode> workingRoot = tab.root;
        QHash<NodeId, SubtreeNode> workingDetached = tab.detachedNodes;
        bool sawReplaceRoot = false;

        for (const RenderOp& op : ops) {
            bool ok = true;
            op.visit([&](const auto& payload) {
                using T = std::decay_t<decltype(payload)>;
                if constexpr (std::is_same_v<T, ReplaceRootOp>) {
                    workingRoot = payload.root;
                    workingDetached.clear();
                    sawReplaceRoot = true;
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
                        // Re-acquire parent pointer after vector mutation.
                        parent = workingRoot->findById(payload.parentId);
                    }

                    if (!childNode.has_value() || parent == nullptr) {
                        ok = false;
                        return;
                    }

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
                } else if constexpr (std::is_same_v<T, SetAttributeOp>) {
                    SubtreeNode* target = findMutableNode(workingRoot, workingDetached, payload.nodeId);
                    if (target == nullptr) {
                        ok = false;
                        return;
                    }
                    target->attributes.insert(payload.name, payload.value);
                } else if constexpr (std::is_same_v<T, RemoveAttributeOp>) {
                    SubtreeNode* target = findMutableNode(workingRoot, workingDetached, payload.nodeId);
                    if (target == nullptr) {
                        ok = false;
                        return;
                    }
                    target->attributes.remove(payload.name);
                } else if constexpr (std::is_same_v<T, SetTextOp>) {
                    SubtreeNode* target = findMutableNode(workingRoot, workingDetached, payload.nodeId);
                    if (target == nullptr) {
                        ok = false;
                        return;
                    }
                    target->text = payload.text;
                } else if constexpr (std::is_same_v<T, SetInternedStylesOp>) {
                    if (!existsAnywhere(workingRoot, workingDetached, payload.nodeId)) {
                        ok = false;
                    }
                } else if constexpr (std::is_same_v<T, ClearStylesOp>) {
                    if (!existsAnywhere(workingRoot, workingDetached, payload.nodeId)) {
                        ok = false;
                    }
                }
            });

            if (!ok) {
                return std::nullopt;
            }
        }

        // All ops validated and applied cleanly: commit mutated DOM atomically.
        tab.root = std::move(workingRoot);
        tab.detachedNodes = std::move(workingDetached);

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
        committed.revision = ++tab.revision;
        committed.ops = ops;
        committed.title = tab.title;
        committed.meta = tab.meta;
        committed.fontFaces = tab.headFontFaces;

        if (tab.root.has_value()) {
            const LocalVssEngine engine(m_capabilities);
            const QHash<NodeId, QStringList>* prevPtr = sawReplaceRoot ? nullptr : &tab.resolvedModifiersByNode;
            VssEngineResult vss = engine.evaluate(
                *tab.root,
                tab.parsedStylesheet,
                m_profile,
                tab.evalState,
                prevPtr);
            tab.resolvedModifiersByNode = std::move(vss.resolvedModifiersByNode);
            committed.styleTable = std::move(vss.styleTable);
            committed.ops.append(vss.styleOps);
            committed.diagnostics.append(vss.diagnostics);
            committed.fontFaces = mergeFontFaces(tab.headFontFaces, vss.activeFontFaces);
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
    if (it == m_tabs.end()) {
        return std::nullopt;
    }
    it->evalState.focusedNodeId = nodeId;
    return restyleTab(it.value(), false);
}

std::optional<RenderCommit> LocalVmlMockHost::setHoveredNode(
    TabId tabId,
    NodeId nodeId,
    bool hovered) {
    QMutexLocker locker(&m_mutex);
    auto it = m_tabs.find(tabId);
    if (it == m_tabs.end()) {
        return std::nullopt;
    }
    if (hovered) {
        it->evalState.hoveredNodeIds.insert(nodeId);
    } else {
        it->evalState.hoveredNodeIds.remove(nodeId);
    }
    return restyleTab(it.value(), false);
}

std::optional<RenderCommit> LocalVmlMockHost::setActiveNode(
    TabId tabId,
    NodeId nodeId,
    bool active) {
    QMutexLocker locker(&m_mutex);
    auto it = m_tabs.find(tabId);
    if (it == m_tabs.end()) {
        return std::nullopt;
    }
    if (active) {
        it->evalState.activeNodeIds.insert(nodeId);
    } else {
        it->evalState.activeNodeIds.remove(nodeId);
    }
    return restyleTab(it.value(), false);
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
            QMutexLocker locker(&m_mutex);
            if (auto it = m_tabs.find(event.tabId); it != m_tabs.end()) {
                if (it->evalState.focusedNodeId == event.nodeId) {
                    it->evalState.focusedNodeId.reset();
                    restyleTab(it.value(), false);
                }
            }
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

bool LocalVmlMockHost::loadPathIntoTab(TabId tabId, const QString& path) {
    notifyNavigation(NavigationEvent{tabId, NavigationEventKind::Started, path, 0, false, {}});

    auto tabIt = m_tabs.find(tabId);
    if (tabIt == m_tabs.end()) {
        return false;
    }
    TabState& tab = tabIt.value();

    // Offline path: check PWA cache first, fall back to Disconnected lifecycle template on miss.
    if (m_simulatedOffline) {
        setConnectionStateLocked(ConnectionState::Disconnected);
        if (const auto cacheIt = m_cache.constFind(path); cacheIt != m_cache.cend()) {
            return renderDocumentIntoTab(tab, cacheIt->body, path, 200, true);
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
    }

    return renderDocumentIntoTab(tab, response.body, path, response.statusCode, false);
}

bool LocalVmlMockHost::renderDocumentIntoTab(
    TabState& tab,
    const QString& vmlBody,
    const QString& path,
    int statusCode,
    bool fromCache) {
    const VmlParseResult parsed = VmlParser::parse(vmlBody, 1);
    if (!parsed.ok || !parsed.document.has_value()) {
        QString errMsg = QStringLiteral("Failed to parse VML for '%1'.").arg(path);
        if (!parsed.diagnostics.isEmpty()) {
            errMsg = parsed.diagnostics.first().message;
        }
        renderLifecycleFallbackIntoTab(tab, LifecycleTemplateKind::Error, path, 500, errMsg);
        return false;
    }

    const ParsedVmlDocument& doc = *parsed.document;

    // Update 4-tier lifecycle store from <head> (replacing live templates and persisting).
    m_lifecycleTemplates.updateFromHead(doc.head.lifecycleTemplates, true);

    QVector<Diagnostic> diagnostics = parsed.diagnostics;
    QVector<VssStylesheetInput> styleInputs;

    for (const auto& source : doc.head.styleSources) {
        if (source.isInline()) {
            const auto& inl = source.asInline();
            styleInputs.append(VssStylesheetInput{
                QStringLiteral("<inline>"),
                inl.type,
                inl.media,
                inl.content,
            });
        } else if (source.isLink()) {
            const auto& link = source.asLink();
            if (!link.type.isEmpty()) {
                const auto linkTypeStatus = classifyStylesheetContentType(link.type, m_capabilities.dialect());
                if (linkTypeStatus == StylesheetContentTypeStatus::DialectMismatch) {
                    diagnostics.append(Diagnostic{
                        DiagnosticSeverity::Info,
                        QStringLiteral("VSS_DIALECT_MISMATCH"),
                        QStringLiteral("Skipping linked stylesheet '%1' with mismatched type '%2'.")
                            .arg(link.href, link.type),
                        std::nullopt,
                    });
                    continue;
                }
            }

            const auto sheetIt = m_stylesheets.constFind(link.href);
            if (sheetIt == m_stylesheets.cend()) {
                diagnostics.append(Diagnostic{
                    DiagnosticSeverity::Warning,
                    QStringLiteral("VSS_STYLESHEET_NOT_FOUND"),
                    QStringLiteral("Linked stylesheet '%1' not registered.").arg(link.href),
                    std::nullopt,
                });
                continue;
            }

            const QString effectiveType = sheetIt->contentType.isEmpty() ? link.type : sheetIt->contentType;
            styleInputs.append(VssStylesheetInput{
                link.href,
                effectiveType,
                link.media,
                sheetIt->body,
            });
        }
    }

    const StylesheetFetcher fetcher = [this](const QString& url) -> std::optional<VssFetchedStylesheet> {
        const auto it = m_stylesheets.constFind(url);
        if (it == m_stylesheets.cend()) {
            return std::nullopt;
        }
        return VssFetchedStylesheet{it->contentType, it->body};
    };

    ParsedVssStylesheet parsedVss = LocalVssParser::parseMultiple(
        styleInputs,
        fetcher,
        m_capabilities.dialect());

    const LocalVssEngine engine(m_capabilities);
    VssEngineResult vss = engine.evaluate(doc.root, parsedVss, m_profile, {}, nullptr);

    tab.root = doc.root;
    tab.detachedNodes.clear();
    tab.parsedStylesheet = std::move(parsedVss);
    tab.headFontFaces = doc.head.fontFaces;
    tab.title = doc.head.title;
    tab.meta = doc.head.meta;
    tab.resolvedModifiersByNode = std::move(vss.resolvedModifiersByNode);
    tab.evalState = {};
    tab.lastLifecycleTemplate.reset();

    RenderCommit commit;
    commit.tabId = tab.id;
    commit.revision = ++tab.revision;
    commit.ops.append(RenderOp::replaceRoot(doc.root));
    commit.ops.append(vss.styleOps);
    commit.styleTable = std::move(vss.styleTable);
    commit.diagnostics = std::move(diagnostics);
    commit.diagnostics.append(vss.diagnostics);
    commit.fontFaces = mergeFontFaces(tab.headFontFaces, vss.activeFontFaces);
    commit.title = tab.title;
    commit.meta = tab.meta;

    tab.lastCommit = commit;
    notifyCommit(commit);
    notifyNavigation(NavigationEvent{tab.id, NavigationEventKind::Committed, path, statusCode, fromCache, {}});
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
        tab.parsedStylesheet = {};
        tab.headFontFaces.clear();
        tab.resolvedModifiersByNode.clear();
        tab.evalState = {};

        RenderCommit commit;
        commit.tabId = tab.id;
        commit.revision = ++tab.revision;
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

    notifyNavigation(NavigationEvent{
        tab.id,
        NavigationEventKind::Failed,
        path,
        statusCode,
        false,
        errorMessage,
    });
}

std::optional<RenderCommit> LocalVmlMockHost::restyleTab(TabState& tab, bool forceEmit) {
    if (!tab.root.has_value()) {
        return std::nullopt;
    }

    const LocalVssEngine engine(m_capabilities);
    VssEngineResult vss = engine.evaluate(
        *tab.root,
        tab.parsedStylesheet,
        m_profile,
        tab.evalState,
        &tab.resolvedModifiersByNode);

    const QVector<FontFaceDescriptor> mergedFaces = mergeFontFaces(tab.headFontFaces, vss.activeFontFaces);
    const bool fontFacesChanged = !tab.lastCommit.has_value() || (tab.lastCommit->fontFaces != mergedFaces);

    if (!forceEmit && vss.styleOps.isEmpty() && !fontFacesChanged) {
        return std::nullopt;
    }

    tab.resolvedModifiersByNode = std::move(vss.resolvedModifiersByNode);

    RenderCommit commit;
    commit.tabId = tab.id;
    commit.revision = ++tab.revision;
    commit.ops = std::move(vss.styleOps);
    commit.styleTable = std::move(vss.styleTable);
    commit.diagnostics = std::move(vss.diagnostics);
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
