#include "fyre/qt/fyre_engine.h"

#include "fyre/qt/fyre_image_provider.h"

#include <QElapsedTimer>

static void initFyreQtQmlResourceImpl() {
    Q_INIT_RESOURCE(fyre_qt_qml);
}

namespace fyre::qt {

using fyre::bridge::ClientProfile;
using fyre::bridge::ColorScheme;
using fyre::bridge::ConnectionState;
using fyre::bridge::ControlState;
using fyre::bridge::DialogRequest;
using fyre::bridge::DialogResponse;
using fyre::bridge::InputEvent;
using fyre::bridge::LifecyclePresentation;
using fyre::bridge::LifecycleTemplate;
using fyre::bridge::LocalVmlMockHost;
using fyre::bridge::NavigationEvent;
using fyre::bridge::NavigationEventKind;
using fyre::bridge::NodeId;
using fyre::bridge::OmarchyTheme;
using fyre::bridge::RenderCommit;
using fyre::bridge::TabId;

void initFyreQtResources() {
    static const bool initialized = []() {
        initFyreQtQmlResourceImpl();
        return true;
    }();
    Q_UNUSED(initialized);
}

FyreTabSession::FyreTabSession(
    LocalVmlMockHost* host,
    TabId tabId,
    FyreFontRegistry* fontRegistry,
    QObject* parent)
    : QObject(parent)
    , m_host(host)
    , m_tabId(tabId)
    , m_fontRegistry(fontRegistry) {
    m_activeDialog.insert(QStringLiteral("active"), false);
    m_lifecycleTemplateVariant.insert(QStringLiteral("active"), false);

    if (m_host != nullptr) {
        m_commitListenerToken = m_host->addCommitListener([this](const RenderCommit& commit) {
            handleHostCommit(commit);
        });
        m_navListenerToken = m_host->addNavigationListener([this](const NavigationEvent& event) {
            handleHostNavigation(event);
        });
        m_dialogReqListenerToken = m_host->addDialogListener([this](const DialogRequest& req) {
            handleHostDialogRequest(req);
        });
        m_dialogRespListenerToken = m_host->addDialogResponseListener([this](const DialogResponse& resp) {
            handleHostDialogResponse(resp);
        });
        m_connListenerToken = m_host->addConnectionStateListener([this](ConnectionState state) {
            handleHostConnectionState(state);
        });

        // Hydrate if the tab already had a commit before session attachment.
        if (const auto last = m_host->lastCommit(m_tabId); last.has_value()) {
            applyCommit(*last);
        }
        updateActiveDialogFromHost();
    }
}

FyreTabSession::~FyreTabSession() {
    if (m_host != nullptr) {
        if (m_commitListenerToken != 0) {
            m_host->removeCommitListener(m_commitListenerToken);
        }
        if (m_navListenerToken != 0) {
            m_host->removeNavigationListener(m_navListenerToken);
        }
        if (m_dialogReqListenerToken != 0) {
            m_host->removeDialogListener(m_dialogReqListenerToken);
        }
        if (m_dialogRespListenerToken != 0) {
            m_host->removeDialogResponseListener(m_dialogRespListenerToken);
        }
        if (m_connListenerToken != 0) {
            m_host->removeConnectionStateListener(m_connListenerToken);
        }
    }
}

qulonglong FyreTabSession::rootNodeId() const {
    return m_store.rootId().has_value() ? static_cast<qulonglong>(*m_store.rootId()) : 0ULL;
}

QVariantList FyreTabSession::diagnosticsVariant() const {
    QVariantList list;
    const auto& diags = m_store.diagnostics();
    list.reserve(diags.size());
    for (const auto& d : diags) {
        QVariantMap item;
        item.insert(QStringLiteral("severity"), fyre::bridge::toWireString(d.severity));
        item.insert(QStringLiteral("code"), d.code);
        item.insert(QStringLiteral("message"), d.message);
        item.insert(QStringLiteral("nodeId"),
            d.nodeId.has_value() ? QVariant::fromValue(static_cast<qulonglong>(*d.nodeId)) : QVariant());
        list.append(item);
    }
    return list;
}

QString FyreTabSession::currentUrl() const {
    return m_host != nullptr ? m_host->currentPath(m_tabId) : QString{};
}

int FyreTabSession::historyDepth() const {
    return m_host != nullptr ? static_cast<int>(m_host->historyEntries(m_tabId).size()) : 0;
}

bool FyreTabSession::canGoBack() const {
    return m_host != nullptr && m_host->canGoBack(m_tabId);
}

bool FyreTabSession::canGoForward() const {
    return m_host != nullptr && m_host->canGoForward(m_tabId);
}

QString FyreTabSession::connectionState() const {
    return m_host != nullptr
        ? fyre::bridge::toWireString(m_host->connectionState())
        : QStringLiteral("disconnected");
}

void FyreTabSession::setLifecycleActionHandler(std::function<void(const QString&)> handler) {
    m_lifecycleActionHandler = std::move(handler);
}

void FyreTabSession::applyCommit(const RenderCommit& commit) {
    QElapsedTimer timer;
    timer.start();

    bool sawReplaceRoot = false;
    for (const auto& op : commit.ops) {
        if (op.kind() == fyre::bridge::RenderOp::Kind::ReplaceRoot) {
            sawReplaceRoot = true;
            break;
        }
    }

    if (m_fontRegistry != nullptr) {
        for (const auto& ff : commit.fontFaces) {
            m_fontRegistry->registerFromDescriptor(ff);
        }
    }

    m_store.applyCommit(commit);

    if (sawReplaceRoot) {
        ++m_rootGeneration;
    }
    ++m_dataVersion;

    rebuildCachedRootVariant();
    m_lastCommitMs = static_cast<double>(timer.nsecsElapsed()) / 1'000'000.0;

    emit stateChanged();
}

void FyreTabSession::refreshFromStore() {
    ++m_dataVersion;
    rebuildCachedRootVariant();
    emit stateChanged();
}

void FyreTabSession::rebuildCachedRootVariant() {
    m_rootNodeVariant = m_store.serializeRoot(m_lifecycleContext, m_fontRegistry);
}

QVariantMap FyreTabSession::nodeVariant(qulonglong nodeId) const {
    return m_store.serializeNode(static_cast<NodeId>(nodeId), m_lifecycleContext, m_fontRegistry, false);
}

QVariantList FyreTabSession::childIds(qulonglong nodeId) const {
    return m_store.childIdsVariant(static_cast<NodeId>(nodeId));
}

void FyreTabSession::activate(qulonglong nodeId) {
    if (m_host == nullptr) {
        return;
    }
    const NodeId nid = static_cast<NodeId>(nodeId);
    if (const FyreNode* node = m_store.node(nid)) {
        const QString lifecycleAction = node->attributes.value(QStringLiteral("action")).trimmed();
        if (!lifecycleAction.isEmpty()
            && (lifecycleAction == QLatin1StringView("retry")
                || lifecycleAction == QLatin1StringView("reload")
                || lifecycleAction == QLatin1StringView("back"))) {
            triggerLifecycleAction(lifecycleAction);
            return;
        }

        if (node->canonicalTag == QLatin1StringView("Link")) {
            const QString href = node->attributes.value(QStringLiteral("href")).trimmed();
            if (!href.isEmpty() && href.startsWith(u'/')) {
                m_host->navigate(m_tabId, href);
                return;
            }
        }
    }

    QString eventName;
    if (const FyreNode* node = m_store.node(nid)) {
        eventName = node->attributes.value(QStringLiteral("onClick"));
        if (eventName.isEmpty()) {
            eventName = node->attributes.value(QStringLiteral("id"));
        }
    }
    m_host->dispatchInputEvent(InputEvent::activate(m_tabId, nid, eventName));
}

void FyreTabSession::editControl(qulonglong nodeId, const QString& kind, const QVariant& value) {
    if (m_host == nullptr) {
        return;
    }
    const NodeId nid = static_cast<NodeId>(nodeId);
    const QString k = kind.trimmed().toLower();
    ControlState state;
    if (k == QLatin1StringView("bool") || k == QLatin1StringView("boolean")) {
        state = ControlState::fromBool(value.toBool());
    } else if (k == QLatin1StringView("number") || k == QLatin1StringView("double") || k == QLatin1StringView("int")) {
        state = ControlState::fromNumber(value.toDouble());
    } else if (k == QLatin1StringView("selection")) {
        if (value.typeId() == QMetaType::QStringList) {
            state = ControlState::fromSelection(value.toStringList());
        } else {
            state = ControlState::fromSelection(QStringList{value.toString()}, value.toInt());
        }
    } else {
        state = ControlState::fromText(value.toString());
    }
    m_host->dispatchInputEvent(InputEvent::editControl(m_tabId, nid, std::move(state)));
}

void FyreTabSession::dispatchCustomEvent(
    qulonglong nodeId,
    const QString& name,
    const QVariantMap& payload) {
    if (m_host == nullptr) {
        return;
    }
    m_host->dispatchInputEvent(
        InputEvent::customEvent(m_tabId, static_cast<NodeId>(nodeId), name, payload));
}

void FyreTabSession::setFocus(qulonglong nodeId, bool focused) {
    if (m_host == nullptr) {
        return;
    }
    m_host->dispatchInputEvent(InputEvent::focusChanged(m_tabId, static_cast<NodeId>(nodeId), focused));
}

void FyreTabSession::setHover(qulonglong nodeId, bool hovered) {
    if (m_host == nullptr) {
        return;
    }
    m_host->setHoveredNode(m_tabId, static_cast<NodeId>(nodeId), hovered);
}

void FyreTabSession::respondDialog(bool accepted, const QString& text) {
    if (m_host == nullptr || !m_activeDialog.value(QStringLiteral("active")).toBool()) {
        return;
    }
    DialogResponse resp;
    resp.requestId = m_activeDialog.value(QStringLiteral("requestId")).toULongLong();
    resp.tabId = m_tabId;
    resp.accepted = accepted;
    if (accepted && m_activeDialog.value(QStringLiteral("kind")).toString() == QLatin1StringView("prompt")) {
        resp.inputText = text;
    }
    m_host->respondDialog(resp);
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
        m_host->goBack(m_tabId);
    } else if (act == QLatin1StringView("dismiss")) {
        m_lifecycleTemplateVariant = QVariantMap{{QStringLiteral("active"), false}};
        emit lifecycleChanged();
    }
}

void FyreTabSession::navigate(const QString& path) {
    if (m_host != nullptr) {
        m_host->navigate(m_tabId, path);
    }
}

void FyreTabSession::goBack() {
    if (m_host != nullptr) {
        m_host->goBack(m_tabId);
    }
}

void FyreTabSession::goForward() {
    if (m_host != nullptr) {
        m_host->goForward(m_tabId);
    }
}

void FyreTabSession::reload() {
    if (m_host != nullptr) {
        m_host->reload(m_tabId);
    }
}

void FyreTabSession::popToRoot() {
    if (m_host != nullptr) {
        m_host->popToRoot(m_tabId);
    }
}

void FyreTabSession::handleHostCommit(const RenderCommit& commit) {
    if (commit.tabId != m_tabId) {
        return;
    }
    applyCommit(commit);
}

void FyreTabSession::handleHostNavigation(const NavigationEvent& event) {
    if (event.tabId != m_tabId) {
        return;
    }

    if (event.kind == NavigationEventKind::Committed) {
        m_lifecycleContext = {};
        if (m_lifecycleTemplateVariant.value(QStringLiteral("active")).toBool()) {
            m_lifecycleTemplateVariant = QVariantMap{{QStringLiteral("active"), false}};
            emit lifecycleChanged();
        }
    } else if (event.kind == NavigationEventKind::Failed) {
        m_lifecycleContext.errorMessage = event.errorMessage;
        m_lifecycleContext.statusCode = event.statusCode;
        m_lifecycleContext.failedURL = event.path;
        // Re-serialize root in case a Replace lifecycle template used <Text context="..."/>.
        rebuildCachedRootVariant();
        ++m_dataVersion;
        emit stateChanged();
        updateLifecycleOverlay(event);
    }

    emit navigationStateChanged();
}

void FyreTabSession::updateLifecycleOverlay(const NavigationEvent& event) {
    if (m_host == nullptr) {
        return;
    }
    const auto tmpl = m_host->lastLifecycleTemplate(m_tabId);
    if (!tmpl.has_value()) {
        return;
    }

    const LifecyclePresentation pres = tmpl->effectivePresentation();
    // Show overlay when presentation is Overlay (e.g., Disconnected / Connecting)
    // and there is still an underlying page in the store.
    const bool showOverlay = (pres == LifecyclePresentation::Overlay);

    QVariantMap out;
    out.insert(QStringLiteral("active"), showOverlay);
    out.insert(QStringLiteral("kind"), fyre::bridge::toWireString(tmpl->kind));
    out.insert(QStringLiteral("tier"), fyre::bridge::toWireString(tmpl->sourceTier));
    out.insert(QStringLiteral("presentation"), fyre::bridge::toWireString(pres));
    out.insert(QStringLiteral("errorMessage"), event.errorMessage);
    out.insert(QStringLiteral("statusCode"), event.statusCode);
    out.insert(QStringLiteral("failedURL"), event.path);

    if (tmpl->parsedRoot.has_value()) {
        out.insert(
            QStringLiteral("root"),
            FyreStore::serializeSubtreeNode(*tmpl->parsedRoot, m_lifecycleContext, m_fontRegistry));
    }

    m_lifecycleTemplateVariant = out;
    emit lifecycleChanged();
}

void FyreTabSession::handleHostDialogRequest(const DialogRequest& request) {
    if (request.tabId != m_tabId) {
        return;
    }
    updateActiveDialogFromHost();
}

void FyreTabSession::handleHostDialogResponse(const DialogResponse& response) {
    if (response.tabId != m_tabId) {
        return;
    }
    updateActiveDialogFromHost();
}

void FyreTabSession::handleHostConnectionState(ConnectionState /*state*/) {
    emit connectionStateChanged();
}

void FyreTabSession::updateActiveDialogFromHost() {
    if (m_host == nullptr) {
        return;
    }
    const auto pending = m_host->pendingDialogs(m_tabId);
    if (pending.isEmpty()) {
        m_activeDialog = QVariantMap{{QStringLiteral("active"), false}};
    } else {
        const DialogRequest& req = pending.first();
        m_activeDialog = QVariantMap{
            {QStringLiteral("active"), true},
            {QStringLiteral("requestId"), QVariant::fromValue(static_cast<qulonglong>(req.requestId))},
            {QStringLiteral("kind"), fyre::bridge::toWireString(req.kind)},
            {QStringLiteral("title"), req.title},
            {QStringLiteral("message"), req.message},
            {QStringLiteral("defaultText"), req.defaultText},
            {QStringLiteral("confirmLabel"), req.confirmLabel.isEmpty() ? QStringLiteral("OK") : req.confirmLabel},
            {QStringLiteral("cancelLabel"), req.cancelLabel.isEmpty() ? QStringLiteral("Cancel") : req.cancelLabel},
        };
    }
    emit activeDialogChanged();
}

FyreEngine::FyreEngine(LocalVmlMockHost* externalHost, QObject* parent)
    : QObject(parent) {
    initFyreQtResources();

    if (externalHost != nullptr) {
        m_host = externalHost;
    } else {
        m_ownedHost = std::make_unique<LocalVmlMockHost>(ClientProfile::omarchyDefault());
        m_host = m_ownedHost.get();
    }
    m_theme = m_host->clientProfile().theme;
}

FyreEngine::~FyreEngine() {
    // Destroy child sessions while m_ownedHost is still alive.
    const auto sessions = findChildren<FyreTabSession*>(QString(), Qt::FindDirectChildrenOnly);
    for (FyreTabSession* s : sessions) {
        delete s;
    }
    m_activeSession = nullptr;
}

QString FyreEngine::acceptHeader() const {
    return m_host != nullptr ? m_host->clientProfile().acceptHeader() : QString{};
}

FyreTabSession* FyreEngine::createSession(const QString& initialPath) {
    if (m_host == nullptr) {
        return nullptr;
    }
    const TabId tabId = m_host->createTab();
    auto* session = new FyreTabSession(m_host, tabId, &m_fontRegistry, this);
    m_activeSession = session;
    emit activeSessionChanged();

    if (!initialPath.isEmpty()) {
        m_host->navigate(tabId, initialPath);
    }
    return session;
}

void FyreEngine::setTheme(const QString& themeId) {
    const auto parsed = fyre::bridge::omarchyThemeFromString(themeId);
    if (!parsed.has_value()) {
        return;
    }

    m_theme = *parsed;
    if (m_host != nullptr) {
        ClientProfile profile = m_host->clientProfile();
        profile.theme = m_theme;
        profile.colorScheme = (m_theme == OmarchyTheme::SystemLight) ? ColorScheme::Light : ColorScheme::Dark;
        m_host->syncClientProfile(profile);
    }

    emit themeChanged();
    emit profileChanged();
}

void FyreEngine::setClientProfile(const ClientProfile& profile) {
    m_theme = profile.theme;
    if (m_host != nullptr) {
        m_host->syncClientProfile(profile);
    }
    emit themeChanged();
    emit profileChanged();
}

void FyreEngine::registerQmlImageProvider(QQmlEngine* qmlEngine) {
    if (qmlEngine == nullptr) {
        return;
    }
    initFyreQtResources();
    if (qmlEngine->imageProvider(QStringLiteral("fyre")) == nullptr) {
        qmlEngine->addImageProvider(QStringLiteral("fyre"), new FyreProceduralImageProvider());
    }
}

} // namespace fyre::qt
