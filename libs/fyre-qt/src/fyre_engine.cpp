#include "fyre/qt/fyre_engine.h"

#include "fyre/qt/fyre_diagnostics.h"
#include "fyre/qt/fyre_image_provider.h"
#include "fyre/qt/fyre_style_parser.h"

#include <QAccessible>
#include <QElapsedTimer>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QTimer>

#include <algorithm>
#include <cmath>

static void initFyreQtQmlResourceImpl() {
    Q_INIT_RESOURCE(fyre_qt_qml);
#ifdef FYRE_HAS_DEBUG_QML_RESOURCES
    Q_INIT_RESOURCE(fyre_qt_debug_qml);
#endif
}

namespace fyre::qt {

using fyre::bridge::ClientProfile;
using fyre::bridge::ColorScheme;
using fyre::bridge::ConnectionState;
using fyre::bridge::ControlState;
using fyre::bridge::DevToolsInfo;
using fyre::bridge::DevToolsOptions;
using fyre::bridge::Diagnostic;
using fyre::bridge::DiagnosticSeverity;
using fyre::bridge::DialectManifest;
using fyre::bridge::DialogRequest;
using fyre::bridge::DialogResponse;
using fyre::bridge::FontFaceDescriptor;
using fyre::bridge::FyreEngineHost;
using fyre::bridge::InputEvent;
using fyre::bridge::LifecyclePresentation;
using fyre::bridge::LifecycleTemplate;
using fyre::bridge::LocalVmlMockHost;
using fyre::bridge::MemoryPressureLevel;
using fyre::bridge::NavigationEvent;
using fyre::bridge::NavigationEventKind;
using fyre::bridge::NodeId;
using fyre::bridge::OmarchyTheme;
using fyre::bridge::ReachabilityState;
using fyre::bridge::Rect;
using fyre::bridge::RenderCommit;
using fyre::bridge::RenderOp;
using fyre::bridge::ScrollMetrics;
using fyre::bridge::TabId;
using fyre::bridge::ViewportMetrics;

void initFyreQtResources() {
    static const bool initialized = []() {
        initFyreQtQmlResourceImpl();
        return true;
    }();
    Q_UNUSED(initialized);
}

// ============================================================================
// FyreTabSession
// ============================================================================

FyreTabSession::FyreTabSession(
    FyreEngineHost* host,
    TabId tabId,
    FyreFontRegistry* fontRegistry,
    FyreElementRegistry* elementRegistry,
    FyreImageLoader* imageLoader,
    QObject* parent)
    : QObject(parent)
    , m_host(host)
    , m_tabId(tabId)
    , m_fontRegistry(fontRegistry)
    , m_imageLoader(imageLoader != nullptr ? imageLoader : &FyreImageLoader::shared())
    , m_store(elementRegistry)
    , m_layoutNotifyTimer(new QTimer(this))
    , m_navigation(new FyreNavigationCoordinator(this)) {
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
            [this](const QString& family, qulonglong sourceNodeId) {
                if (sourceNodeId != 0 && m_store.node(static_cast<NodeId>(sourceNodeId)) != nullptr) {
                    dispatchCustomEvent(sourceNodeId, QStringLiteral("load"),
                        QVariantMap{{QStringLiteral("family"), family}});
                }
                if (m_store.rootId().has_value()) {
                    refreshFromStore();
                }
            });
        connect(m_fontRegistry, &FyreFontRegistry::fontLoadFailed, this,
            [this](const QString& family, const QString& errorMessage, qulonglong sourceNodeId) {
                if (sourceNodeId != 0 && m_store.node(static_cast<NodeId>(sourceNodeId)) != nullptr) {
                    dispatchCustomEvent(sourceNodeId, QStringLiteral("error"),
                        QVariantMap{
                            {QStringLiteral("family"), family},
                            {QStringLiteral("message"), errorMessage},
                        });
                }
            });
    }

    if (m_host != nullptr) {
        m_reducedMotion = m_host->clientProfile().reducedMotion;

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

QVariantMap FyreTabSession::rootNodeVariant() const {
    return m_store.serializeRoot(m_lifecycleContext, m_fontRegistry.data());
}

qulonglong FyreTabSession::focusedNodeId() const {
    return m_store.focusedNodeId().has_value() ? static_cast<qulonglong>(*m_store.focusedNodeId()) : 0ULL;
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

bool FyreTabSession::isOffline() const {
    if (m_networkOffline) {
        return true;
    }
    if (m_host == nullptr) {
        return true;
    }
    const ConnectionState cs = m_host->connectionState();
    return cs == ConnectionState::Disconnected;
}

void FyreTabSession::setActiveTabFlag(bool active) {
    if (m_isActiveTab == active) {
        return;
    }
    m_isActiveTab = active;
    if (m_isActiveTab && m_host != nullptr) {
        m_host->geometry().reset();
        if (m_lastViewport.width > 0.0 && m_lastViewport.height > 0.0) {
            m_host->geometry().updateViewport(m_lastViewport);
        }
        for (auto it = m_store.nodesById().cbegin(); it != m_store.nodesById().cend(); ++it) {
            const NodeId nid = it.key();
            if (const auto box = m_geometry.layoutBox(nid); box.has_value()) {
                m_host->geometry().updateNode(
                    nid,
                    *box,
                    m_geometry.isRendered(nid),
                    0,
                    m_geometry.scrollMetrics(nid),
                    m_geometry.renderedText(nid));
            }
        }
    }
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

void FyreTabSession::applyCommit(const RenderCommit& commit) {
    QElapsedTimer timer;
    timer.start();

    bool sawReplaceRoot = false;
    const fyre::bridge::SubtreeNode* fallbackSubtree = nullptr;
    for (const auto& op : commit.ops) {
        if (op.kind() == RenderOp::Kind::ReplaceRoot) {
            sawReplaceRoot = true;
            if (const auto* rr = op.getIf<fyre::bridge::ReplaceRootOp>()) {
                fallbackSubtree = &rr->root;
            }
            break;
        }
    }

    // Preserve FyreStore under Replace lifecycle fallback overlays when a live page exists.
    if (commit.isLifecycleFallback && m_store.rootId().has_value() && fallbackSubtree != nullptr) {
        QVariantMap out;
        out.insert(QStringLiteral("active"), true);
        out.insert(QStringLiteral("presentation"), QStringLiteral("replace"));
        out.insert(QStringLiteral("kind"), QStringLiteral("error"));
        out.insert(QStringLiteral("tier"), QStringLiteral("default"));
        out.insert(QStringLiteral("errorMessage"), m_lifecycleContext.errorMessage);
        out.insert(QStringLiteral("statusCode"), m_lifecycleContext.statusCode);
        out.insert(QStringLiteral("failedURL"), m_lifecycleContext.failedURL);

        if (m_host != nullptr) {
            if (const auto tmpl = m_host->lastLifecycleTemplate(m_tabId); tmpl.has_value()) {
                out.insert(QStringLiteral("kind"), fyre::bridge::toWireString(tmpl->kind));
                out.insert(QStringLiteral("tier"), fyre::bridge::toWireString(tmpl->sourceTier));
                out.insert(QStringLiteral("presentation"),
                    fyre::bridge::toWireString(tmpl->effectivePresentation()));
            }
        }
        out.insert(QStringLiteral("root"),
            FyreStore::serializeSubtreeNode(*fallbackSubtree, m_lifecycleContext, m_fontRegistry.data()));
        m_lifecycleTemplateVariant = out;
        emit lifecycleChanged();
        return;
    }

    // Sequence-gap detection: request full resync (FYRE-BRIDGE-001) on missed incremental commit
    if (!sawReplaceRoot && !m_inResync && m_lastCommitRevision > 0
        && commit.revision > m_lastCommitRevision + 1) {
        const QString msg = QStringLiteral(
            "Commit sequence gap detected for tab %1 (expected revision %2, received %3); requesting resync.")
                                .arg(static_cast<qulonglong>(m_tabId))
                                .arg(m_lastCommitRevision + 1)
                                .arg(commit.revision);
        FyreDiagnostics::shared().emitDiagnostic(
            DiagnosticSeverity::Warning, DiagnosticCodes::kBridgeSequenceGap, msg);
        m_store.appendRuntimeDiagnostic(Diagnostic{
            DiagnosticSeverity::Warning,
            QString::fromLatin1(DiagnosticCodes::kBridgeSequenceGap.data(),
                DiagnosticCodes::kBridgeSequenceGap.size()),
            msg,
            std::nullopt,
        });

        if (m_host != nullptr) {
            m_inResync = true;
            const bool resynced = m_host->requestResync(m_tabId);
            m_inResync = false;
            if (resynced) {
                return;
            }
        }
    }

    if (m_fontRegistry != nullptr) {
        for (const auto& ff : commit.fontFaces) {
            m_fontRegistry->registerFromDescriptor(ff);
        }
    }

    const auto prevFocus = m_store.focusedNodeId();
    QVector<NodeId> removedIds;
    m_store.applyCommit(commit, &removedIds);
    if (commit.revision > 0) {
        m_lastCommitRevision = commit.revision;
    }

    if (sawReplaceRoot) {
        ++m_rootGeneration;
        m_geometry.reset();
        if (m_lastViewport.width > 0.0 && m_lastViewport.height > 0.0) {
            m_geometry.updateViewport(m_lastViewport);
        }
        if (m_isActiveTab && m_host != nullptr) {
            m_host->geometry().reset();
            if (m_lastViewport.width > 0.0 && m_lastViewport.height > 0.0) {
                m_host->geometry().updateViewport(m_lastViewport);
            }
        }
    } else if (!removedIds.isEmpty()) {
        for (NodeId rid : removedIds) {
            m_geometry.removeNode(rid);
            if (m_isActiveTab && m_host != nullptr) {
                m_host->geometry().removeNode(rid);
            }
        }
        scheduleLayoutNotification();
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
    ++m_dataVersion;
    emit stateChanged();
}

QVariantMap FyreTabSession::nodeVariant(qulonglong nodeId) const {
    return m_store.serializeNode(static_cast<NodeId>(nodeId), m_lifecycleContext, m_fontRegistry.data(), false);
}

QVariantList FyreTabSession::childIds(qulonglong nodeId) const {
    return m_store.childIdsVariant(static_cast<NodeId>(nodeId));
}

void FyreTabSession::activate(qulonglong nodeId) {
    if (m_host == nullptr) {
        return;
    }
    const NodeId nid = static_cast<NodeId>(nodeId);
    const FyreNode* node = m_store.node(nid);
    if (node == nullptr) {
        FyreDiagnostics::shared().emitDiagnostic(
            DiagnosticSeverity::Warning,
            DiagnosticCodes::kEventStaleNode,
            QStringLiteral("Ignored activate() on stale/unknown nodeId %1.").arg(nodeId),
            nid);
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
            navigate(href);
            return;
        }
    }

    QString eventName = node->attributes.value(QStringLiteral("onClick"));
    if (eventName.isEmpty()) {
        eventName = node->attributes.value(QStringLiteral("id"));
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
        const double num = value.toDouble();
        state = ControlState::fromNumber(std::isfinite(num) ? num : 0.0);
    } else if (k == QLatin1StringView("selection")) {
        if (value.typeId() == QMetaType::QStringList) {
            state = ControlState::fromSelection(value.toStringList());
        } else {
            state = ControlState::fromSelection(QStringList{value.toString()}, value.toInt());
        }
    } else if (k == QLatin1StringView("date")) {
        state = ControlState::fromDate(value.toString());
    } else if (k == QLatin1StringView("multi_date") || k == QLatin1StringView("multidate")) {
        state = ControlState::fromMultiDate(value.toStringList());
    } else if (k == QLatin1StringView("color")) {
        state = ControlState::fromColor(value.toString());
    } else {
        state = ControlState::fromText(value.toString());
    }
    m_host->dispatchInputEvent(InputEvent::editControl(m_tabId, nid, std::move(state)));
}

void FyreTabSession::updateBinding(
    qulonglong nodeId,
    const QString& attributeName,
    const QVariant& value,
    const QString& eventName) {
    if (m_host == nullptr || attributeName.trimmed().isEmpty()) {
        return;
    }
    QString encoded;
    if (value.typeId() == QMetaType::Bool) {
        encoded = value.toBool() ? QStringLiteral("true") : QStringLiteral("false");
    } else {
        encoded = value.toString();
    }
    m_host->dispatchInputEvent(InputEvent::attributeMutation(
        m_tabId, static_cast<NodeId>(nodeId), attributeName.trimmed(), encoded, eventName));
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

bool FyreTabSession::dispatchCustomEventJson(
    qulonglong nodeId,
    const QString& name,
    const QString& detailJson) {
    if (m_host == nullptr) {
        return false;
    }
    const QString trimmed = detailJson.trimmed();
    QVariantMap payload;
    if (!trimmed.isEmpty()) {
        // Validate any RFC 8259 JSON value by wrapping in an array
        QJsonParseError err{};
        const QByteArray wrapped = "[" + trimmed.toUtf8() + "]";
        const QJsonDocument doc = QJsonDocument::fromJson(wrapped, &err);
        if (err.error != QJsonParseError::NoError || !doc.isArray() || doc.array().size() != 1) {
            const QString msg = QStringLiteral(
                "Invalid JSON payload for custom event '%1' on node %2: %3")
                                    .arg(name)
                                    .arg(nodeId)
                                    .arg(err.errorString());
            FyreDiagnostics::shared().emitDiagnostic(
                DiagnosticSeverity::Error, DiagnosticCodes::kEventPayloadInvalid, msg,
                static_cast<NodeId>(nodeId));
            m_store.appendRuntimeDiagnostic(Diagnostic{
                DiagnosticSeverity::Error,
                QString::fromLatin1(DiagnosticCodes::kEventPayloadInvalid.data(),
                    DiagnosticCodes::kEventPayloadInvalid.size()),
                msg,
                static_cast<NodeId>(nodeId),
            });
            emit stateChanged();
            return false;
        }
        const QJsonValue v = doc.array().first();
        if (v.isObject()) {
            payload = v.toObject().toVariantMap();
        } else {
            payload.insert(QStringLiteral("value"), v.toVariant());
        }
    }

    m_host->dispatchInputEvent(
        InputEvent::customEvent(m_tabId, static_cast<NodeId>(nodeId), name, payload));
    return true;
}

void FyreTabSession::dispatchKeyEvent(
    qulonglong nodeId,
    const QString& key,
    const QString& code,
    bool isDown,
    quint32 modifiers) {
    if (m_host == nullptr) {
        return;
    }
    m_host->dispatchInputEvent(
        InputEvent::keyEvent(m_tabId, static_cast<NodeId>(nodeId), key, code, isDown, modifiers));
}

void FyreTabSession::dispatchImeEvent(
    qulonglong nodeId,
    const QString& phase,
    const QString& text) {
    if (m_host == nullptr) {
        return;
    }
    const QString low = phase.trimmed().toLower();
    fyre::bridge::ImePhase imePhase = fyre::bridge::ImePhase::Update;
    if (low == QLatin1StringView("start") || low == QLatin1StringView("begin")) {
        imePhase = fyre::bridge::ImePhase::Start;
    } else if (low == QLatin1StringView("end") || low == QLatin1StringView("commit")) {
        imePhase = fyre::bridge::ImePhase::End;
    }
    m_host->dispatchInputEvent(
        InputEvent::imeEvent(m_tabId, static_cast<NodeId>(nodeId), imePhase, text));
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
    const NodeId nid = static_cast<NodeId>(nodeId);
    m_host->dispatchInputEvent(InputEvent::hoverEvent(m_tabId, nid, hovered));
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
        if (m_navigation != nullptr) {
            m_navigation->dismissErrorBanner();
        }
        if (m_host->canGoBack(m_tabId) && m_host->lastLifecycleTemplate(m_tabId).has_value()) {
            m_host->goBack(m_tabId);
        }
    }
}

void FyreTabSession::navigate(const QString& path) {
    if (m_host == nullptr) {
        return;
    }
    if (!FyreWindowCoordinator::isUrlSchemeAllowed(path)) {
        const QString msg = QStringLiteral("Blocked unsafe navigation target '%1'.").arg(path);
        FyreDiagnostics::shared().emitDiagnostic(
            DiagnosticSeverity::Warning, DiagnosticCodes::kNavigationBlocked, msg);
        if (m_navigation != nullptr) {
            m_navigation->showErrorBanner(
                QString::fromLatin1(DiagnosticCodes::kNavigationBlocked.data(),
                    DiagnosticCodes::kNavigationBlocked.size()),
                msg, path, 403);
        }
        return;
    }
    m_host->navigate(m_tabId, path);
}

void FyreTabSession::goBack() {
    if (m_host != nullptr) {
        if (!m_host->goBack(m_tabId) && m_navigation != nullptr) {
            const QString msg = QStringLiteral("Cannot navigate back: already at start of history.");
            FyreDiagnostics::shared().emitDiagnostic(
                DiagnosticSeverity::Warning, DiagnosticCodes::kNavigationBounds, msg);
            m_navigation->showErrorBanner(
                QString::fromLatin1(DiagnosticCodes::kNavigationBounds.data(),
                    DiagnosticCodes::kNavigationBounds.size()),
                msg);
        }
    }
}

void FyreTabSession::goForward() {
    if (m_host != nullptr) {
        if (!m_host->goForward(m_tabId) && m_navigation != nullptr) {
            const QString msg = QStringLiteral("Cannot navigate forward: already at end of history.");
            FyreDiagnostics::shared().emitDiagnostic(
                DiagnosticSeverity::Warning, DiagnosticCodes::kNavigationBounds, msg);
            m_navigation->showErrorBanner(
                QString::fromLatin1(DiagnosticCodes::kNavigationBounds.data(),
                    DiagnosticCodes::kNavigationBounds.size()),
                msg);
        }
    }
}

bool FyreTabSession::goHistory(int delta) {
    if (m_host == nullptr) {
        return false;
    }
    if (!m_host->goHistory(m_tabId, static_cast<qint64>(delta))) {
        const QString msg = QStringLiteral("History delta %1 is out of bounds.").arg(delta);
        FyreDiagnostics::shared().emitDiagnostic(
            DiagnosticSeverity::Warning, DiagnosticCodes::kNavigationBounds, msg);
        if (m_navigation != nullptr) {
            m_navigation->showErrorBanner(
                QString::fromLatin1(DiagnosticCodes::kNavigationBounds.data(),
                    DiagnosticCodes::kNavigationBounds.size()),
                msg);
        }
        return false;
    }
    return true;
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

void FyreTabSession::reportViewLoadError(
    qulonglong nodeId,
    const QString& tagName,
    const QString& errorMessage) {
    const NodeId nid = static_cast<NodeId>(nodeId);
    const QString msg = QStringLiteral("Custom view <%1> failed to load and was fault-isolated: %2")
                            .arg(tagName, errorMessage);
    FyreDiagnostics::shared().emitDiagnostic(
        DiagnosticSeverity::Error, DiagnosticCodes::kViewFaultIsolated, msg, nid);
    m_store.appendRuntimeDiagnostic(Diagnostic{
        DiagnosticSeverity::Error,
        QString::fromLatin1(DiagnosticCodes::kViewFaultIsolated.data(),
            DiagnosticCodes::kViewFaultIsolated.size()),
        msg,
        nid,
    });
    emit stateChanged();
}

void FyreTabSession::loadFontFaceNode(
    qulonglong nodeId,
    const QString& family,
    const QString& src,
    const QString& weight,
    const QString& style,
    const QString& display) {
    if (m_fontRegistry == nullptr || family.trimmed().isEmpty()) {
        return;
    }
    FontFaceDescriptor desc;
    desc.family = family.trimmed();
    desc.src = src.trimmed();
    desc.weight = weight.trimmed().isEmpty() ? QStringLiteral("400") : weight.trimmed();
    desc.style = style.trimmed().isEmpty() ? QStringLiteral("normal") : style.trimmed();
    desc.display = display.trimmed().isEmpty() ? QStringLiteral("swap") : display.trimmed();
    m_fontRegistry->registerFromDescriptor(desc, static_cast<NodeId>(nodeId));
}

void FyreTabSession::scheduleLayoutNotification() {
    if (m_layoutNotifyTimer != nullptr && !m_layoutNotifyTimer->isActive()) {
        m_layoutNotifyTimer->start();
    }
}

void FyreTabSession::reportNodeGeometry(
    qulonglong nodeId,
    double x,
    double y,
    double width,
    double height,
    bool visible,
    double zIndex,
    const QString& renderedText) {
    if (nodeId == 0) {
        return;
    }
    const auto safe = [](double v) { return std::isfinite(v) ? v : 0.0; };
    const Rect r{safe(x), safe(y), std::max(0.0, safe(width)), std::max(0.0, safe(height))};
    const std::optional<QString> textOpt = renderedText.isEmpty() ? std::nullopt : std::optional<QString>(renderedText);
    const qint64 zOrd = static_cast<qint64>(std::llround(safe(zIndex)));
    m_geometry.updateNode(static_cast<NodeId>(nodeId), r, visible, zOrd, std::nullopt, textOpt);
    if (m_host != nullptr && m_isActiveTab) {
        m_host->geometry().updateNode(static_cast<NodeId>(nodeId), r, visible, zOrd, std::nullopt, textOpt);
    }
    scheduleLayoutNotification();
}

void FyreTabSession::removeNodeGeometry(qulonglong nodeId) {
    if (nodeId == 0) {
        return;
    }
    m_geometry.removeNode(static_cast<NodeId>(nodeId));
    if (m_host != nullptr && m_isActiveTab) {
        m_host->geometry().removeNode(static_cast<NodeId>(nodeId));
    }
    scheduleLayoutNotification();
}

QVariantMap FyreTabSession::nodeGeometry(qulonglong nodeId) const {
    if (nodeId == 0) {
        return QVariantMap{{QStringLiteral("found"), false}};
    }
    const auto box = m_geometry.layoutBox(static_cast<NodeId>(nodeId));
    if (!box.has_value()) {
        return QVariantMap{{QStringLiteral("found"), false}};
    }
    return QVariantMap{
        {QStringLiteral("found"), true},
        {QStringLiteral("x"), box->x},
        {QStringLiteral("y"), box->y},
        {QStringLiteral("width"), box->width},
        {QStringLiteral("height"), box->height},
        {QStringLiteral("visible"), m_geometry.isRendered(static_cast<NodeId>(nodeId))},
    };
}

void FyreTabSession::reportScrollMetrics(
    qulonglong nodeId,
    double contentWidth,
    double contentHeight,
    double offsetX,
    double offsetY,
    double viewportWidth,
    double viewportHeight) {
    if (nodeId == 0) {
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
    m_geometry.updateScroll(static_cast<NodeId>(nodeId), sm);
    if (m_host != nullptr && m_isActiveTab) {
        m_host->geometry().updateScroll(static_cast<NodeId>(nodeId), sm);
    }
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
    m_geometry.updateViewport(vp);
    if (m_isActiveTab) {
        m_host->geometry().updateViewport(vp);
    }
    m_host->setViewport(m_tabId, vp);
}

void FyreTabSession::notifyAccessibilityAnnouncement(qulonglong nodeId, const QString& message) {
    if (message.trimmed().isEmpty()) {
        return;
    }
    if (QAccessible::isActive()) {
        QAccessibleEvent ev(this, QAccessible::Alert);
        QAccessible::updateAccessibility(&ev);
    }
    emit accessibilityAnnouncement(nodeId, message);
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
        const QVariantMap newSnapshot = m_store.createFrozenSnapshot(m_lifecycleContext, m_fontRegistry.data());
        if (m_navigation != nullptr) {
            m_navigation->applyNavigationEvent(event, m_lastCommittedSnapshot, newSnapshot);
        }
        m_lastCommittedSnapshot = newSnapshot;
    } else if (event.kind == NavigationEventKind::Failed) {
        m_lifecycleContext.errorMessage = event.errorMessage;
        m_lifecycleContext.statusCode = event.statusCode;
        m_lifecycleContext.failedURL = event.path;

        const QString code = (event.statusCode == 403)
            ? QString::fromLatin1(DiagnosticCodes::kNavigationBlocked.data(),
                  DiagnosticCodes::kNavigationBlocked.size())
            : QString::fromLatin1(DiagnosticCodes::kNavigationRouteFailed.data(),
                  DiagnosticCodes::kNavigationRouteFailed.size());
        FyreDiagnostics::shared().emitDiagnostic(
            DiagnosticSeverity::Warning, code,
            event.errorMessage.isEmpty()
                ? QStringLiteral("Navigation to '%1' failed.").arg(event.path)
                : event.errorMessage);

        updateLifecycleOverlay(event);
        const bool overlayActive = m_lifecycleTemplateVariant.value(QStringLiteral("active")).toBool();
        if (m_navigation != nullptr) {
            if (overlayActive) {
                m_navigation->dismissErrorBanner();
            } else {
                m_navigation->showErrorBanner(code, event.errorMessage, event.path, event.statusCode);
            }
        }

        if (!overlayActive) {
            // Re-emit stateChanged in case a cold-start Replace lifecycle template used <Text context="..."/>.
            ++m_dataVersion;
            emit stateChanged();
        }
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
    // Show overlay when presentation is Overlay OR when Replace overlays an existing FyreStore page.
    const bool showOverlay = (pres == LifecyclePresentation::Overlay)
        || (pres == LifecyclePresentation::Replace && m_store.rootId().has_value());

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
            FyreStore::serializeSubtreeNode(*tmpl->parsedRoot, m_lifecycleContext, m_fontRegistry.data()));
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
    m_pendingDialogs.clear();
    m_pendingDialogs.reserve(pending.size());
    for (const DialogRequest& req : pending) {
        m_pendingDialogs.append(QVariantMap{
            {QStringLiteral("active"), true},
            {QStringLiteral("requestId"), QVariant::fromValue(static_cast<qulonglong>(req.requestId))},
            {QStringLiteral("kind"), fyre::bridge::toWireString(req.kind)},
            {QStringLiteral("title"), req.title},
            {QStringLiteral("message"), req.message},
            {QStringLiteral("defaultText"), req.defaultText},
            {QStringLiteral("confirmLabel"), req.confirmLabel.isEmpty() ? QStringLiteral("OK") : req.confirmLabel},
            {QStringLiteral("cancelLabel"), req.cancelLabel.isEmpty() ? QStringLiteral("Cancel") : req.cancelLabel},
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
    , m_elementRegistry(elementRegistry != nullptr ? elementRegistry : &FyreElementRegistry::shared())
    , m_imageLoader(&FyreImageLoader::shared())
    , m_networkMonitor(new FyreNetworkMonitor(this))
    , m_environmentMonitor(new FyreEnvironmentMonitor(this, this))
    , m_windowCoordinator(new FyreWindowCoordinator(this, this))
    , m_deepLinkRouter(new FyreDeepLinkRouter(this, this)) {
    initFyreQtResources();

    if (externalHost != nullptr) {
        m_host = externalHost;
    } else {
        m_ownedHost = std::make_unique<LocalVmlMockHost>(ClientProfile::omarchyDefault());
        m_host = m_ownedHost.get();
    }
    m_theme = m_host->clientProfile().theme;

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

void FyreEngine::registerDefaultCapabilities() {
    m_capabilities.registerCapability(std::make_shared<QtClipboardCapability>());
    m_capabilities.registerCapability(std::make_shared<QtFilePickerCapability>());
    m_capabilities.registerCapability(std::make_shared<QtShareCapability>());
}

void FyreEngine::wireHostHooks() {
    if (m_host == nullptr) {
        return;
    }
    for (const QString& capId : m_capabilities.capabilityIds()) {
        m_host->registerCapabilityId(capId);
    }
    QPointer<FyreEngine> self(this);
    m_host->setCapabilityHook([self](const QString& capId, const QString& method, const QString& payloadJson) {
        if (!self) {
            return QString{};
        }
        return self->m_capabilities.invokeJson(capId, method, payloadJson);
    });
    m_host->setNativeFunctionHook(
        [self](TabId tabId, NodeId nodeId, const QString& fnName, const QString& argJson) {
            if (!self || self->m_elementRegistry == nullptr) {
                return QString{};
            }
            return self->m_elementRegistry->invokeFunction(tabId, nodeId, fnName, argJson);
        });
}

bool FyreEngine::start() {
    if (m_started && !m_shutdown) {
        return true;
    }
    if (m_host == nullptr) {
        return false;
    }
    if (!m_host->start()) {
        return false;
    }
    m_started = true;
    m_shutdown = false;
    wireHostHooks();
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

    const QVector<TabId> tabIds = openTabIds();
    for (TabId tid : tabIds) {
        if (FyreTabSession* s = m_sessions.take(tid)) {
            delete s;
        }
        if (m_host != nullptr && m_host->hasTab(tid)) {
            m_host->closeTab(tid);
        }
    }
    m_sessions.clear();
    if (m_activeSession != nullptr) {
        m_activeSession = nullptr;
        emit activeSessionChanged();
    }
    emit tabsChanged();

    if (m_host != nullptr) {
        m_host->setCapabilityHook(nullptr);
        m_host->setNativeFunctionHook(nullptr);
        m_host->flushStorage();
        m_host->shutdown();
    }
}

LocalVmlMockHost* FyreEngine::localMockHost() const {
    return qobject_cast<LocalVmlMockHost*>(m_host.data());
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
    const TabId tabId = m_host->createTab();
    auto* sess = new FyreTabSession(m_host.data(), tabId, &m_fontRegistry, m_elementRegistry, m_imageLoader.data(), this);
    sess->setEnvironmentMonitor(m_environmentMonitor);
    sess->setReducedMotion(m_host->clientProfile().reducedMotion);
    sess->setNetworkOffline(!m_networkMonitor->isConnected());
    for (FyreTabSession* existing : std::as_const(m_sessions)) {
        if (existing != nullptr) {
            existing->setActiveTabFlag(false);
        }
    }
    sess->setActiveTabFlag(true);
    m_sessions.insert(tabId, sess);
    m_activeSession = sess;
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

bool FyreEngine::closeTab(qulonglong tabId) {
    const TabId tid = static_cast<TabId>(tabId);
    const auto it = m_sessions.find(tid);
    if (it == m_sessions.end()) {
        return false;
    }
    FyreTabSession* victim = it.value();
    m_sessions.erase(it);

    const bool wasActive = (m_activeSession == victim);
    delete victim;

    if (m_host != nullptr && m_host->hasTab(tid)) {
        m_host->closeTab(tid);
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

FyreTabSession* FyreEngine::session(qulonglong tabId) const {
    return m_sessions.value(static_cast<TabId>(tabId), nullptr);
}

bool FyreEngine::setActiveTab(qulonglong tabId) {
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

QString FyreEngine::acceptHeader() const {
    return m_host != nullptr ? m_host->clientProfile().acceptHeader() : QString{};
}

void FyreEngine::setTheme(const QString& themeId) {
    const auto parsed = fyre::bridge::omarchyThemeFromString(themeId);
    if (!parsed.has_value()) {
        return;
    }

    m_hasExplicitThemeOverride = true;
    const bool themeDidChange = (m_theme != *parsed);
    m_theme = *parsed;
    bool profileDidChange = false;
    if (m_host != nullptr) {
        ClientProfile profile = m_host->clientProfile();
        const ColorScheme nextScheme = (m_theme == OmarchyTheme::SystemLight) ? ColorScheme::Light : ColorScheme::Dark;
        if (profile.theme != m_theme || profile.colorScheme != nextScheme) {
            profile.theme = m_theme;
            profile.colorScheme = nextScheme;
            m_host->syncClientProfile(profile);
            profileDidChange = true;
        }
    }

    if (themeDidChange) {
        emit themeChanged();
    }
    if (profileDidChange || themeDidChange) {
        emit profileChanged();
    }
}

void FyreEngine::setClientProfile(const ClientProfile& profile) {
    const bool themeDidChange = (m_theme != profile.theme);
    const bool profileDidChange = (m_host == nullptr) || (m_host->clientProfile() != profile);
    m_theme = profile.theme;
    if (m_host != nullptr && profileDidChange) {
        m_host->syncClientProfile(profile);
    }
    for (FyreTabSession* s : std::as_const(m_sessions)) {
        if (s != nullptr) {
            s->setReducedMotion(profile.reducedMotion);
        }
    }
    if (themeDidChange) {
        emit themeChanged();
    }
    if (profileDidChange) {
        emit profileChanged();
    }
}

void FyreEngine::registerCapability(std::shared_ptr<FyreCapabilityProvider> provider) {
    if (!provider) {
        return;
    }
    const QString capId = provider->capabilityId();
    m_capabilities.registerCapability(std::move(provider));
    if (m_host != nullptr) {
        m_host->registerCapabilityId(capId);
    }
    syncDialectManifest();
}

bool FyreEngine::unregisterCapability(const QString& capabilityId) {
    if (!m_capabilities.unregisterCapability(capabilityId)) {
        return false;
    }
    if (m_host != nullptr) {
        m_host->unregisterCapabilityId(capabilityId);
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
    m_host->capabilities() = m_elementRegistry->makeDialectCapabilities();
    m_host->syncDialectCapabilities();
    return m_host->registerDialectManifest(currentDialectManifest());
}

DialectManifest FyreEngine::currentDialectManifest() const {
    if (m_elementRegistry == nullptr) {
        return {};
    }
    return m_elementRegistry->makeDialectManifest(m_capabilities.capabilityIds());
}

QString FyreEngine::currentDialectManifestJson() const {
    if (m_host == nullptr) {
        return {};
    }
    return m_host->dialectManifestToJson(currentDialectManifest());
}

std::optional<DevToolsInfo> FyreEngine::startDevTools(const DevToolsOptions& options) {
    if (m_host == nullptr) {
        return std::nullopt;
    }
    return m_host->startDevTools(options);
}

void FyreEngine::stopDevTools() {
    if (m_host != nullptr) {
        m_host->stopDevTools();
    }
}

std::optional<DevToolsInfo> FyreEngine::devToolsInfo() const {
    if (m_host == nullptr) {
        return std::nullopt;
    }
    return m_host->queryDevToolsInfo();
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
        m_host->notifyMemoryPressure(level);
    }
    emit memoryPressureHandled(static_cast<int>(level));
}

void FyreEngine::triggerMemoryPressure(const QString& level) {
    const QString low = level.trimmed().toLower();
    if (low == QLatin1StringView("critical")) {
        handleMemoryPressure(MemoryPressureLevel::Critical);
    } else if (low == QLatin1StringView("warning") || low == QLatin1StringView("moderate")) {
        handleMemoryPressure(MemoryPressureLevel::Warning);
    } else {
        handleMemoryPressure(MemoryPressureLevel::Normal);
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
        if (m_host != nullptr) {
            ts.history = m_host->historyEntries(tid);
            ts.historyIndex = m_host->historyIndex(tid);
        }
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
        closeTab(static_cast<qulonglong>(tid));
    }

    QVector<TabId> restoredIds;
    for (const auto& ts : state.tabs) {
        const QString url = !ts.currentUrl.isEmpty()
            ? ts.currentUrl
            : (!ts.history.isEmpty() ? ts.history.last() : QString{});
        if (FyreTabSession* s = openTab(url)) {
            restoredIds.append(static_cast<TabId>(s->tabId()));
        }
    }

    if (!restoredIds.isEmpty()) {
        const int targetIdx = std::clamp(state.activeTabIndex, 0, static_cast<int>(restoredIds.size()) - 1);
        setActiveTab(static_cast<qulonglong>(restoredIds[targetIdx]));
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

#ifndef NDEBUG
void FyreEngine::setDiagnosticsHudVisible(bool visible) {
    if (m_diagnosticsHudVisible != visible) {
        m_diagnosticsHudVisible = visible;
        emit diagnosticsOverlayChanged();
    }
}

void FyreEngine::setHighlightedNode(qulonglong nodeId) {
    if (m_highlightedNodeId != nodeId) {
        m_highlightedNodeId = nodeId;
        emit diagnosticsOverlayChanged();
    }
}

void FyreEngine::clearHighlightedNode() {
    setHighlightedNode(0);
}

QVariantMap FyreEngine::diagnosticsOverlaySnapshot() const {
    QVariantMap out;
    out.insert(QStringLiteral("visible"), m_diagnosticsHudVisible);
    out.insert(QStringLiteral("highlightedNodeId"), m_highlightedNodeId);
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
