#include "fyre/qt/fyre_window_coordinator.h"

#include "fyre/qt/fyre_diagnostics.h"
#include "fyre/qt/fyre_engine.h"

#include <fyre/bridge/url_sanitizer.hpp>

#include <QDesktopServices>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

#include <algorithm>

namespace fyre::qt {

namespace {

bool isDeniedScheme(const QString& lowered) {
    return lowered.isEmpty()
        || lowered == QLatin1StringView("javascript")
        || lowered == QLatin1StringView("vbscript")
        || lowered == QLatin1StringView("file")
        || lowered == QLatin1StringView("data")
        || lowered == QLatin1StringView("intent")
        || lowered == QLatin1StringView("content");
}

bool hasControlOrTraversal(const QString& raw) {
    if (raw.contains(QLatin1Char('\r')) || raw.contains(QLatin1Char('\n')) || raw.contains(QLatin1Char('\0'))
        || raw.contains(QLatin1Char('\\'))) {
        return true;
    }
    const QString decoded = QUrl::fromPercentEncoding(raw.toUtf8());
    if (decoded.contains(QLatin1Char('\r')) || decoded.contains(QLatin1Char('\n')) || decoded.contains(QLatin1Char('\0'))
        || decoded.contains(QLatin1Char('\\'))) {
        return true;
    }
    const QStringList segments = decoded.split(u'/', Qt::SkipEmptyParts);
    for (const QString& seg : segments) {
        if (seg == QLatin1StringView("..") || seg == QLatin1StringView(".")) {
            return true;
        }
    }
    return false;
}

} // namespace

// ============================================================================
// FyreWindowCoordinator
// ============================================================================

FyreWindowCoordinator::FyreWindowCoordinator(FyreEngine* engine, QObject* parent)
    : QObject(parent)
    , m_engine(engine) {}

void FyreWindowCoordinator::setWindowFactory(WindowFactory factory) {
    m_factory = std::move(factory);
}

bool FyreWindowCoordinator::isUrlSchemeAllowed(const QString& rawUrl) {
    return fyre::bridge::sanitizeUrl(toStdString(rawUrl), fyre::bridge::UrlContext::Navigation).has_value();
}

quint64 FyreWindowCoordinator::openWindow(
    const QString& url,
    const QString& title,
    int width,
    int height) {
    const auto safeUrl = fyre::bridge::sanitizeUrl(toStdString(url), fyre::bridge::UrlContext::Navigation);
    if (!safeUrl.has_value()) {
        const QString reason = QStringLiteral("Rejected unsafe window URL '%1'.").arg(url);
        FyreDiagnostics::shared().emitDiagnostic(
            DiagnosticSeverity::Warning,
            DiagnosticCodes::kNavigationBlocked,
            reason);
        emit windowRejected(url, reason);
        return 0;
    }

    FyreWindowRecord rec;
    rec.windowId = m_nextWindowId++;
    rec.url = toQString(*safeUrl);
    rec.title = title.isEmpty() ? rec.url : title;
    rec.width = std::clamp(width, 320, 4096);
    rec.height = std::clamp(height, 240, 4096);

    if (m_engine != nullptr) {
        if (FyreTabSession* tab = m_engine->openTab(rec.url)) {
            rec.tabId = tab->rawTabId();
        }
    }

    if (m_factory && !m_factory(rec)) {
        if (m_engine != nullptr && rec.tabId != fyre::bridge::kInvalidTabId) {
            m_engine->closeTab(rec.tabId);
        }
        return 0;
    }

    m_windows.insert(rec.windowId, rec);
    emit windowOpened(nodeIdToString(rec.windowId), rec.url);
    return rec.windowId;
}

bool FyreWindowCoordinator::closeWindow(quint64 windowId) {
    const auto it = m_windows.find(windowId);
    if (it == m_windows.end()) {
        return false;
    }
    const fyre::bridge::TabId tid = it->tabId;
    m_windows.erase(it);
    if (m_engine != nullptr && tid != fyre::bridge::kInvalidTabId) {
        m_engine->closeTab(tid);
    }
    emit windowClosed(nodeIdToString(windowId));
    return true;
}

QVector<quint64> FyreWindowCoordinator::windowIds() const {
    QVector<quint64> ids = m_windows.keys().toVector();
    std::sort(ids.begin(), ids.end());
    return ids;
}

std::optional<FyreWindowRecord> FyreWindowCoordinator::windowRecord(quint64 windowId) const {
    const auto it = m_windows.constFind(windowId);
    return it == m_windows.cend() ? std::nullopt : std::optional<FyreWindowRecord>(it.value());
}

// ============================================================================
// FyreDeepLinkRouter
// ============================================================================

FyreDeepLinkRouter::FyreDeepLinkRouter(FyreEngine* engine, QObject* parent)
    : QObject(parent)
    , m_engine(engine) {}

FyreDeepLinkRouter::~FyreDeepLinkRouter() {
    for (const QString& scheme : m_schemes) {
        QDesktopServices::unsetUrlHandler(scheme);
    }
}

void FyreDeepLinkRouter::registerScheme(const QString& scheme) {
    const QString lowered = scheme.trimmed().toLower();
    if (isDeniedScheme(lowered)) {
        return;
    }
    if (!m_schemes.contains(lowered)) {
        m_schemes.append(lowered);
        QDesktopServices::setUrlHandler(lowered, this, "handleDeepLink");
    }
}

void FyreDeepLinkRouter::unregisterScheme(const QString& scheme) {
    const QString lowered = scheme.trimmed().toLower();
    if (m_schemes.removeAll(lowered) > 0) {
        QDesktopServices::unsetUrlHandler(lowered);
    }
}

bool FyreDeepLinkRouter::isSafeDeepLink(const QUrl& url, const QStringList& allowedSchemes) {
    if (!url.isValid() || url.isEmpty()) {
        return false;
    }
    const QString raw = url.toString(QUrl::FullyEncoded);
    const QString scheme = url.scheme().toLower();
    if (isDeniedScheme(scheme) || !url.userInfo().isEmpty()) {
        return false;
    }
    if (!allowedSchemes.isEmpty() && !allowedSchemes.contains(scheme)) {
        return false;
    }
    if (scheme == QLatin1StringView("http") || scheme == QLatin1StringView("https")
        || scheme == QLatin1StringView("fyre")) {
        return fyre::bridge::sanitizeUrl(toStdString(raw), fyre::bridge::UrlContext::DeepLink).has_value();
    }
    // Custom app-registered scheme: reject traversal, control chars, userinfo, and protocol-relative ambiguity
    if (hasControlOrTraversal(raw) || hasControlOrTraversal(url.path())) {
        return false;
    }
    return true;
}

QString FyreDeepLinkRouter::mapDeepLinkToPath(const QUrl& url) {
    QString path = url.path();
    const QString host = url.host();
    if (!host.isEmpty() && url.scheme().compare(QLatin1StringView("https"), Qt::CaseInsensitive) != 0
        && url.scheme().compare(QLatin1StringView("http"), Qt::CaseInsensitive) != 0) {
        path = QStringLiteral("/") + host + (path.startsWith(u'/') || path.isEmpty() ? path : (QStringLiteral("/") + path));
    }
    if (path.isEmpty()) {
        path = QStringLiteral("/");
    }
    if (!path.startsWith(u'/')) {
        path.prepend(u'/');
    }
    return path;
}

bool FyreDeepLinkRouter::handleDeepLink(const QUrl& url) {
    if (!isSafeDeepLink(url, m_schemes)) {
        const QString reason = QStringLiteral("Rejected unsafe deep link '%1'.").arg(url.toString());
        FyreDiagnostics::shared().emitDiagnostic(
            DiagnosticSeverity::Warning,
            DiagnosticCodes::kNavigationBlocked,
            reason);
        emit deepLinkRejected(url, reason);
        return false;
    }

    const QString targetPath = mapDeepLinkToPath(url);
    if (m_engine != nullptr) {
        if (FyreTabSession* active = m_engine->activeSession()) {
            active->navigate(targetPath);
        } else {
            (void)m_engine->openTab(targetPath);
        }
    }
    emit deepLinkRouted(url, targetPath);
    return true;
}

// ============================================================================
// FyreRestorableSessionState (64 KB JSON budget)
// ============================================================================

std::optional<QByteArray> FyreRestorableSessionState::toJson() const {
    auto encode = [&](const QVector<FyreRestorableTabState>& currentTabs) -> QByteArray {
        QJsonArray tabsArr;
        for (const auto& t : currentTabs) {
            QJsonArray histArr;
            for (const QString& u : t.history) {
                histArr.append(u);
            }
            tabsArr.append(QJsonObject{
                {QStringLiteral("currentUrl"), t.currentUrl},
                {QStringLiteral("history"), histArr},
                {QStringLiteral("historyIndex"), t.historyIndex},
            });
        }
        QJsonObject root{
            {QStringLiteral("schemaVersion"), schemaVersion},
            {QStringLiteral("themeId"), themeId},
            {QStringLiteral("activeTabIndex"), activeTabIndex},
            {QStringLiteral("tabs"), tabsArr},
            {QStringLiteral("metadata"), QJsonObject::fromVariantMap(metadata)},
        };
        return QJsonDocument(root).toJson(QJsonDocument::Compact);
    };

    QVector<FyreRestorableTabState> working = tabs;
    QByteArray encoded = encode(working);
    if (encoded.size() <= kMaxJsonBytes) {
        return encoded;
    }

    bool trimmedAny = true;
    while (encoded.size() > kMaxJsonBytes && trimmedAny) {
        trimmedAny = false;
        for (auto& tab : working) {
            if (tab.history.size() > 1 && tab.historyIndex > 0) {
                tab.history.removeFirst();
                --tab.historyIndex;
                trimmedAny = true;
            } else if (tab.history.size() > 1) {
                tab.history.removeLast();
                trimmedAny = true;
            }
        }
        if (trimmedAny) {
            encoded = encode(working);
        }
    }

    if (encoded.size() > kMaxJsonBytes) {
        return std::nullopt;
    }
    return encoded;
}

std::optional<FyreRestorableSessionState> FyreRestorableSessionState::fromJson(const QByteArray& json) {
    if (json.isEmpty() || json.size() > kMaxJsonBytes) {
        return std::nullopt;
    }
    const QJsonDocument doc = QJsonDocument::fromJson(json);
    if (!doc.isObject()) {
        return std::nullopt;
    }
    const QJsonObject root = doc.object();
    if (root.value(QStringLiteral("schemaVersion")).toInt(-1) != kSchemaVersion) {
        return std::nullopt;
    }

    FyreRestorableSessionState state;
    state.schemaVersion = kSchemaVersion;
    state.themeId = root.value(QStringLiteral("themeId")).toString(QStringLiteral("tokyo-night"));
    state.activeTabIndex = std::max(0, root.value(QStringLiteral("activeTabIndex")).toInt(0));
    state.metadata = root.value(QStringLiteral("metadata")).toObject().toVariantMap();

    const QJsonArray tabsArr = root.value(QStringLiteral("tabs")).toArray();
    for (const QJsonValue& val : tabsArr) {
        if (!val.isObject()) {
            continue;
        }
        const QJsonObject obj = val.toObject();
        FyreRestorableTabState ts;
        ts.currentUrl = obj.value(QStringLiteral("currentUrl")).toString();
        for (const QJsonValue& h : obj.value(QStringLiteral("history")).toArray()) {
            ts.history.append(h.toString());
        }
        ts.historyIndex = std::clamp(
            obj.value(QStringLiteral("historyIndex")).toInt(0),
            0,
            std::max(0, static_cast<int>(ts.history.size()) - 1));
        state.tabs.append(std::move(ts));
    }
    return state;
}

} // namespace fyre::qt
