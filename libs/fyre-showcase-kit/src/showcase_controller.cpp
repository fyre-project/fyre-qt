#include "fyre/showcase/showcase_controller.h"

#include "fyre/showcase/showcase_documents.h"

#include <QElapsedTimer>
#include <QJsonDocument>
#include <QJsonObject>

#include <algorithm>
#include <cmath>

namespace fyre::showcase {

using fyre::bridge::ClientProfile;
using fyre::bridge::ColorScheme;
using fyre::bridge::DialogKind;
using fyre::bridge::DialogResponse;
using fyre::bridge::FontFaceDescriptor;
using fyre::bridge::InputEvent;
using fyre::bridge::LocalVmlMockHost;
using fyre::bridge::MockRouteResponse;
using fyre::bridge::NodeId;
using fyre::bridge::NodeKind;
using fyre::bridge::OmarchyTheme;
using fyre::bridge::RenderOp;
using fyre::bridge::SubtreeNode;
using fyre::bridge::TargetPlatform;
using fyre::qt::FyreEngine;
using fyre::qt::FyreNode;
using fyre::qt::FyreTabSession;

namespace {

std::optional<RenderOp> buildTextOpForElement(
    const fyre::qt::FyreStore& store,
    QStringView htmlId,
    const QString& newText) {
    const FyreNode* el = store.findByElementId(htmlId);
    if (el == nullptr) {
        return std::nullopt;
    }
    for (NodeId cid : el->children) {
        if (const FyreNode* child = store.node(cid); child != nullptr && child->kind == NodeKind::Text) {
            return RenderOp::setText(cid, newText);
        }
    }
    return RenderOp::setAttribute(el->id, QStringLiteral("text"), newText);
}

std::optional<RenderOp> buildAttrOpForElement(
    const fyre::qt::FyreStore& store,
    QStringView htmlId,
    const QString& attrName,
    const QString& attrValue) {
    const FyreNode* el = store.findByElementId(htmlId);
    if (el == nullptr) {
        return std::nullopt;
    }
    return RenderOp::setAttribute(el->id, attrName, attrValue);
}

void appendHtmlEscaped(QString& out, QStringView text) {
    for (const QChar ch : text) {
        switch (ch.unicode()) {
        case '&':
            out.append(QLatin1StringView("&amp;"));
            break;
        case '<':
            out.append(QLatin1StringView("&lt;"));
            break;
        case '>':
            out.append(QLatin1StringView("&gt;"));
            break;
        case '"':
            out.append(QLatin1StringView("&quot;"));
            break;
        default:
            out.append(ch);
            break;
        }
    }
}

void appendHighlightedSpan(QString& out, QStringView style, QStringView rawText) {
    if (rawText.isEmpty()) {
        return;
    }
    out.append(QLatin1StringView("<span style=\""));
    out.append(style);
    out.append(QLatin1StringView("\">"));
    appendHtmlEscaped(out, rawText);
    out.append(QLatin1StringView("</span>"));
}

bool isVmlNameStart(QChar ch) {
    return ch.isLetter() || ch == u'_' || ch == u':';
}

bool isVmlNameChar(QChar ch) {
    return ch.isLetterOrNumber() || ch == u'_' || ch == u'-' || ch == u':' || ch == u'.';
}

bool isIdentStart(QChar ch) {
    return ch.isLetter() || ch == u'_';
}

bool isIdentChar(QChar ch) {
    return ch.isLetterOrNumber() || ch == u'_' || ch == u'-';
}

QString highlightVmlSinglePass(
    QStringView src,
    const QString& cTag,
    const QString& cAttr,
    const QString& cStr,
    const QString& cKw,
    const QString& cMuted) {
    const QString tagStyle = QStringLiteral("color:%1;font-weight:600").arg(cTag);
    const QString attrStyle = QStringLiteral("color:%1").arg(cAttr);
    const QString strStyle = QStringLiteral("color:%1").arg(cStr);
    const QString kwStyle = QStringLiteral("color:%1;font-weight:600").arg(cKw);
    const QString mutedStyle = QStringLiteral("color:%1").arg(cMuted);

    QString out;
    out.reserve(src.size() * 2);

    const qsizetype n = src.size();
    qsizetype i = 0;
    while (i < n) {
        if (src[i] != u'<') {
            const qsizetype start = i;
            while (i < n && src[i] != u'<') {
                ++i;
            }
            appendHtmlEscaped(out, src.mid(start, i - start));
            continue;
        }

        // XML comment: <!-- ... -->
        if (src.mid(i).startsWith(QLatin1StringView("<!--"))) {
            const qsizetype end = src.indexOf(QLatin1StringView("-->"), i + 4);
            const qsizetype stop = (end >= 0) ? (end + 3) : n;
            appendHighlightedSpan(out, mutedStyle, src.mid(i, stop - i));
            i = stop;
            continue;
        }

        // CDATA section: <![CDATA[ ... ]]>
        if (src.mid(i).startsWith(QLatin1StringView("<![CDATA["))) {
            appendHighlightedSpan(out, mutedStyle, src.mid(i, 9));
            i += 9;
            const qsizetype end = src.indexOf(QLatin1StringView("]]>"), i);
            if (end >= 0) {
                appendHtmlEscaped(out, src.mid(i, end - i));
                appendHighlightedSpan(out, mutedStyle, src.mid(end, 3));
                i = end + 3;
            } else {
                appendHtmlEscaped(out, src.mid(i));
                i = n;
            }
            continue;
        }

        // Doctype / declaration: <!doctype ...>
        if (i + 1 < n && src[i + 1] == u'!') {
            const qsizetype end = src.indexOf(u'>', i + 2);
            const qsizetype stop = (end >= 0) ? (end + 1) : n;
            appendHighlightedSpan(out, kwStyle, src.mid(i, stop - i));
            i = stop;
            continue;
        }

        // Processing instruction: <? ... ?>
        if (i + 1 < n && src[i + 1] == u'?') {
            const qsizetype end = src.indexOf(QLatin1StringView("?>"), i + 2);
            const qsizetype stop = (end >= 0) ? (end + 2) : n;
            appendHighlightedSpan(out, mutedStyle, src.mid(i, stop - i));
            i = stop;
            continue;
        }

        // Opening or closing element tag: <Tag attr="val"> or </Tag>
        if (i + 1 < n && src[i + 1] == u'/') {
            out.append(QLatin1StringView("&lt;/"));
            i += 2;
        } else {
            out.append(QLatin1StringView("&lt;"));
            ++i;
        }

        if (i < n && isVmlNameStart(src[i])) {
            const qsizetype nameStart = i;
            while (i < n && isVmlNameChar(src[i])) {
                ++i;
            }
            appendHighlightedSpan(out, tagStyle, src.mid(nameStart, i - nameStart));
        }

        // Parse attributes cleanly until '>'
        while (i < n) {
            const QChar ch = src[i];
            if (ch == u'>') {
                out.append(QLatin1StringView("&gt;"));
                ++i;
                break;
            }
            if (ch == u'/' && i + 1 < n && src[i + 1] == u'>') {
                out.append(QLatin1StringView("/&gt;"));
                i += 2;
                break;
            }
            if (ch.isSpace()) {
                out.append(ch);
                ++i;
                continue;
            }
            if (isVmlNameStart(ch)) {
                const qsizetype attrStart = i;
                while (i < n && isVmlNameChar(src[i])) {
                    ++i;
                }
                appendHighlightedSpan(out, attrStyle, src.mid(attrStart, i - attrStart));
                continue;
            }
            if (ch == u'=') {
                out.append(u'=');
                ++i;
                continue;
            }
            if (ch == u'"' || ch == u'\'') {
                const QChar quote = ch;
                const qsizetype strStart = i++;
                while (i < n && src[i] != quote) {
                    ++i;
                }
                if (i < n) {
                    ++i;
                }
                appendHighlightedSpan(out, strStyle, src.mid(strStart, i - strStart));
                continue;
            }
            appendHtmlEscaped(out, src.mid(i, 1));
            ++i;
        }
    }

    return out;
}

QString highlightVssSinglePass(
    QStringView src,
    const QString& cAttr,
    const QString& cStr,
    const QString& cKw,
    const QString& cMuted) {
    const QString attrStyle = QStringLiteral("color:%1").arg(cAttr);
    const QString strStyle = QStringLiteral("color:%1").arg(cStr);
    const QString kwStyle = QStringLiteral("color:%1;font-weight:600").arg(cKw);
    const QString mutedStyle = QStringLiteral("color:%1").arg(cMuted);

    QString out;
    out.reserve(src.size() * 2);

    const qsizetype n = src.size();
    qsizetype i = 0;
    while (i < n) {
        const QChar ch = src[i];
        if (ch == u'/' && i + 1 < n && src[i + 1] == u'*') {
            const qsizetype end = src.indexOf(QLatin1StringView("*/"), i + 2);
            const qsizetype stop = (end >= 0) ? (end + 2) : n;
            appendHighlightedSpan(out, mutedStyle, src.mid(i, stop - i));
            i = stop;
            continue;
        }
        if (ch == u'/' && i + 1 < n && src[i + 1] == u'/') {
            const qsizetype end = src.indexOf(u'\n', i + 2);
            const qsizetype stop = (end >= 0) ? end : n;
            appendHighlightedSpan(out, mutedStyle, src.mid(i, stop - i));
            i = stop;
            continue;
        }
        if (ch == u'"' || ch == u'\'') {
            const QChar quote = ch;
            const qsizetype start = i++;
            while (i < n) {
                if (src[i] == u'\\' && i + 1 < n) {
                    i += 2;
                    continue;
                }
                if (src[i] == quote) {
                    ++i;
                    break;
                }
                ++i;
            }
            appendHighlightedSpan(out, strStyle, src.mid(start, i - start));
            continue;
        }
        if (ch == u'@' && i + 1 < n && src[i + 1].isLetter()) {
            const qsizetype start = i++;
            while (i < n && (src[i].isLetter() || src[i] == u'-')) {
                ++i;
            }
            appendHighlightedSpan(out, kwStyle, src.mid(start, i - start));
            continue;
        }
        if (ch == u'-' && i + 2 < n && src[i + 1] == u'-' && isIdentChar(src[i + 2])) {
            const qsizetype start = i;
            i += 2;
            while (i < n && isIdentChar(src[i])) {
                ++i;
            }
            appendHighlightedSpan(out, attrStyle, src.mid(start, i - start));
            continue;
        }
        if (isIdentStart(ch)) {
            const qsizetype start = i++;
            while (i < n && isIdentChar(src[i])) {
                ++i;
            }
            if (i < n && src[i] == u'(') {
                appendHighlightedSpan(out, attrStyle, src.mid(start, i - start));
            } else {
                appendHtmlEscaped(out, src.mid(start, i - start));
            }
            continue;
        }
        appendHtmlEscaped(out, src.mid(i, 1));
        ++i;
    }

    return out;
}

QString highlightJsonSinglePass(
    QStringView src,
    const QString& cTag,
    const QString& cAttr,
    const QString& cStr,
    const QString& cKw) {
    const QString tagStyle = QStringLiteral("color:%1").arg(cTag);
    const QString attrStyle = QStringLiteral("color:%1").arg(cAttr);
    const QString strStyle = QStringLiteral("color:%1").arg(cStr);
    const QString kwStyle = QStringLiteral("color:%1;font-weight:600").arg(cKw);

    QString out;
    out.reserve(src.size() * 2);

    const qsizetype n = src.size();
    qsizetype i = 0;
    while (i < n) {
        const QChar ch = src[i];
        if (ch == u'"') {
            const qsizetype start = i++;
            while (i < n) {
                if (src[i] == u'\\' && i + 1 < n) {
                    i += 2;
                    continue;
                }
                if (src[i] == u'"') {
                    ++i;
                    break;
                }
                ++i;
            }
            qsizetype peek = i;
            while (peek < n && src[peek].isSpace()) {
                ++peek;
            }
            const bool isKey = (peek < n && src[peek] == u':');
            appendHighlightedSpan(out, isKey ? attrStyle : strStyle, src.mid(start, i - start));
            continue;
        }
        if (ch.isLetter()) {
            const qsizetype start = i++;
            while (i < n && src[i].isLetter()) {
                ++i;
            }
            const QStringView word = src.mid(start, i - start);
            if (word == QLatin1StringView("true")
                || word == QLatin1StringView("false")
                || word == QLatin1StringView("null")) {
                appendHighlightedSpan(out, kwStyle, word);
            } else {
                appendHtmlEscaped(out, word);
            }
            continue;
        }
        if (ch.isDigit() || (ch == u'-' && i + 1 < n && src[i + 1].isDigit())) {
            const qsizetype start = i++;
            while (i < n && (src[i].isDigit() || src[i] == u'.' || src[i] == u'e'
                             || src[i] == u'E' || src[i] == u'+' || src[i] == u'-')) {
                ++i;
            }
            appendHighlightedSpan(out, tagStyle, src.mid(start, i - start));
            continue;
        }
        appendHtmlEscaped(out, src.mid(i, 1));
        ++i;
    }

    return out;
}

} // namespace

ShowcaseController::ShowcaseController(QObject* parent)
    : QObject(parent)
    , m_host(std::make_unique<LocalVmlMockHost>(ClientProfile::omarchyDefault()))
    , m_engine(std::make_unique<FyreEngine>(m_host.get())) {
    registerAllRoutesAndStylesheets();

    m_host->setInputHandler([this](const InputEvent& event) {
        handleInputEvent(event);
    });

    m_session = m_engine->createSession();
    m_session->setLifecycleActionHandler([this](const QString& action) {
        handleLifecycleAction(action);
    });

    connect(m_session, &FyreTabSession::stateChanged, this, [this]() {
        m_lastCommitMs = m_session->lastCommitMs();
        ++m_totalCommits;
        emit telemetryChanged();
    });

    connect(m_session, &FyreTabSession::navigationStateChanged, this, [this]() {
        const QString cur = m_session->currentUrl();
        if (!cur.isEmpty() && cur != m_activeRoutePath) {
            m_activeRoutePath = cur;
            emit activeRouteChanged();
        }
    });

    connect(m_engine.get(), &FyreEngine::themeChanged, this, &ShowcaseController::themeChanged);
    connect(m_engine.get(), &FyreEngine::profileChanged, this, &ShowcaseController::profileChanged);

    selectRoute(QStringLiteral("/counter"));
}

ShowcaseController::~ShowcaseController() {
    m_engine.reset();
    m_host.reset();
}

QString ShowcaseController::activeRouteTitle() const {
    if (const auto r = findShowcaseRoute(m_activeRoutePath); r.has_value()) {
        return r->title;
    }
    return m_activeRoutePath;
}

QString ShowcaseController::activeRouteSubtitle() const {
    if (const auto r = findShowcaseRoute(m_activeRoutePath); r.has_value()) {
        return r->subtitle;
    }
    return {};
}

QString ShowcaseController::targetPlatform() const {
    return fyre::bridge::toWireString(m_host->clientProfile().target);
}

QString ShowcaseController::qtVssSource() const {
    return ShowcaseDocuments::qtVss();
}

QString ShowcaseController::tokensVssSource() const {
    return ShowcaseDocuments::tokensVss();
}

QString ShowcaseController::currentManifestJson() const {
    return m_engine != nullptr ? m_engine->currentDialectManifestJson() : QString{};
}

bool ShowcaseController::reducedMotion() const {
    return m_session != nullptr && m_session->reducedMotion();
}

bool ShowcaseController::simulatedOffline() const {
    return m_host->isSimulatedOffline();
}

void ShowcaseController::registerAllRoutesAndStylesheets() {
    m_host->registerStylesheet(
        QStringLiteral("/styles/tokens.vss"),
        QStringLiteral("text/qt+vss"),
        ShowcaseDocuments::tokensVss());

    m_host->registerStylesheet(
        QStringLiteral("/styles/qt.vss"),
        QStringLiteral("text/qt+vss"),
        ShowcaseDocuments::qtVss());

    auto registerShowcasePath = [this](const QString& path) {
        m_host->registerRoute(path, [this, path](const ClientProfile& profile) {
            const int depth = m_session != nullptr ? std::max(1, m_session->historyDepth()) : 1;
            const QString vml = ShowcaseDocuments::vmlForRoute(path, profile, depth);
            m_currentVmlSource = vml;
            emit sourceChanged();
            return MockRouteResponse::ok(vml, QStringLiteral("text/qt+vml"), true);
        });
    };

    for (const auto& route : allShowcaseRoutes()) {
        registerShowcasePath(route.path);
    }
    registerShowcasePath(QStringLiteral("/navigation/detail/1"));
    registerShowcasePath(QStringLiteral("/navigation/detail/2"));

    // Uncached lifecycle probe route for offline cache-miss demo.
    m_host->registerRoute(QStringLiteral("/lifecycle/uncached"), [](const ClientProfile&) {
        return MockRouteResponse::ok(
            QStringLiteral(
                "<!doctype qt+vml><vml><body><Card><Text>Live uncached route reached!</Text></Card></body></vml>"),
            QStringLiteral("text/qt+vml"),
            false);
    });

    // Dedicated HTTP 503 failure route for lifecycle Error Replace template demo.
    m_host->registerRoute(QStringLiteral("/lifecycle/error-503"), [](const ClientProfile&) {
        return MockRouteResponse::serviceUnavailable();
    });
}

void ShowcaseController::selectRoute(const QString& path) {
    if (path.isEmpty() || m_session == nullptr) {
        return;
    }

    // Ensure clean online state when jumping between top-level showcase routes from the rail.
    if (!path.startsWith(QLatin1StringView("/lifecycle/"))) {
        if (m_host->isSimulatedOffline()) {
            m_host->setSimulatedOffline(false);
            emit lifecycleStateChanged();
        }
        m_host->clearAllSimulatedStatusOverrides();
    }

    m_activeRoutePath = path;
    m_injectedFaultIds.clear();
    m_navModalOpen = false;

    m_host->navigate(static_cast<fyre::bridge::TabId>(m_session->tabId()), path);

    if (path == QLatin1StringView("/counter")) {
        syncCounterNodes();
    } else if (path == QLatin1StringView("/vss")) {
        syncVssDemoNodes();
    } else if (path == QLatin1StringView("/controls")) {
        syncControlsButtons();
    } else if (path == QLatin1StringView("/forms")) {
        syncFormSummary();
    } else if (path == QLatin1StringView("/indicators")) {
        syncIndicatorNodes();
    } else if (path == QLatin1StringView("/collections")) {
        syncCollectionFilter();
    } else if (path == QLatin1StringView("/animations")) {
        syncAnimationNodes();
    } else if (path == QLatin1StringView("/graphics")) {
        syncGraphicsControls();
    }

    emit activeRouteChanged();
}

void ShowcaseController::reloadCurrent() {
    if (m_session != nullptr) {
        m_host->reload(static_cast<fyre::bridge::TabId>(m_session->tabId()));
    }
}

void ShowcaseController::setTheme(const QString& themeId) {
    m_engine->setTheme(themeId);
    if (m_activeRoutePath == QLatin1StringView("/desktop-native")) {
        syncDesktopNativeRoute();
    }
}

void ShowcaseController::setTargetPlatform(const QString& target) {
    const auto parsed = fyre::bridge::targetPlatformFromString(target);
    if (!parsed.has_value()) {
        return;
    }

    ClientProfile profile = m_host->clientProfile();
    profile.target = *parsed;

    switch (*parsed) {
    case TargetPlatform::Omarchy:
        profile.compositor = QStringLiteral("hyprland");
        profile.tiling = true;
        profile.osVersion = QStringLiteral("omarchy-4");
        break;
    case TargetPlatform::Kde:
        profile.compositor = QStringLiteral("kwin");
        profile.tiling = false;
        profile.osVersion = QStringLiteral("plasma-6.3");
        break;
    case TargetPlatform::Gnome:
        profile.compositor = QStringLiteral("mutter");
        profile.tiling = false;
        profile.osVersion = QStringLiteral("gnome-48");
        break;
    case TargetPlatform::Wayland:
        profile.compositor = QStringLiteral("wayland-generic");
        profile.tiling = true;
        profile.osVersion = QStringLiteral("linux-wayland");
        break;
    case TargetPlatform::MacOS:
        profile.compositor = QStringLiteral("quartz");
        profile.tiling = false;
        profile.osVersion = QStringLiteral("macos-15");
        break;
    case TargetPlatform::Windows:
        profile.compositor = QStringLiteral("dwm");
        profile.tiling = false;
        profile.osVersion = QStringLiteral("windows-11");
        break;
    case TargetPlatform::Embedded:
        profile.compositor = QStringLiteral("eglfs");
        profile.tiling = true;
        profile.osVersion = QStringLiteral("qt-embedded-6.12");
        break;
    }

    m_engine->setClientProfile(profile);
    if (m_activeRoutePath == QLatin1StringView("/desktop-native")) {
        syncDesktopNativeRoute();
    }
}

void ShowcaseController::setSimulatedOffline(bool offline) {
    m_host->setSimulatedOffline(offline);
    if (m_engine != nullptr && m_engine->networkMonitor() != nullptr) {
        fyre::bridge::ReachabilityState rs;
        rs.isConnected = !offline;
        rs.interfaceKind = offline ? QStringLiteral("none") : QStringLiteral("wifi");
        m_engine->networkMonitor()->setSimulatedReachability(rs);
    }
    emit lifecycleStateChanged();
}

void ShowcaseController::simulateLifecycleState(const QString& state) {
    if (m_session == nullptr) {
        return;
    }
    const QString s = state.trimmed().toLower();
    const auto tabId = static_cast<fyre::bridge::TabId>(m_session->tabId());

    if (s == QLatin1StringView("online")) {
        setSimulatedOffline(false);
        m_host->clearAllSimulatedStatusOverrides();
        const QString curPath = m_host->currentPath(tabId);
        if (curPath == QLatin1StringView("/lifecycle/error-503")
            || curPath == QLatin1StringView("/lifecycle/uncached")) {
            if (m_host->canGoBack(tabId)) {
                m_host->goBack(tabId);
            } else {
                m_host->navigate(tabId, QStringLiteral("/lifecycle"));
            }
        } else {
            m_host->reload(tabId);
        }
    } else if (s == QLatin1StringView("offline")) {
        setSimulatedOffline(true);
        m_host->navigate(tabId, QStringLiteral("/lifecycle/uncached"));
    } else if (s == QLatin1StringView("connecting")) {
        m_host->simulateConnectionState(tabId, fyre::bridge::ConnectionState::Connecting);
    } else if (s == QLatin1StringView("error-503")) {
        setSimulatedOffline(false);
        m_host->setSimulatedStatusOverride(QStringLiteral("/lifecycle/error-503"), 503);
        m_host->navigate(tabId, QStringLiteral("/lifecycle/error-503"));
    } else if (s == QLatin1StringView("launch")) {
        m_host->simulateConnectionState(tabId, fyre::bridge::ConnectionState::Launch);
    } else if (s == QLatin1StringView("pressure-warning")) {
        m_engine->handleMemoryPressure(fyre::bridge::MemoryPressureLevel::Warning);
    } else if (s == QLatin1StringView("pressure-critical")) {
        m_engine->handleMemoryPressure(fyre::bridge::MemoryPressureLevel::Critical);
    }
    emit lifecycleStateChanged();
}

void ShowcaseController::setReducedMotion(bool reduced) {
    if (m_engine != nullptr && m_engine->environmentMonitor() != nullptr) {
        m_engine->environmentMonitor()->setReducedMotion(reduced);
    } else if (m_session != nullptr) {
        m_session->setReducedMotion(reduced);
    }
    emit lifecycleStateChanged();
}

QString ShowcaseController::lineNumbersText(const QString& source) const {
    const int lines = std::max(1, static_cast<int>(source.count(u'\n')) + 1);
    QStringList nums;
    nums.reserve(lines);
    for (int i = 1; i <= lines; ++i) {
        nums.append(QString::number(i));
    }
    return nums.join(u'\n');
}

QString ShowcaseController::highlightSourceHtml(const QString& source, const QString& kind) const {
    const QVariantMap pal = theme();
    const QString cTag = pal.value(QStringLiteral("accent"), QStringLiteral("#7aa2f7")).toString();
    const QString cAttr = pal.value(QStringLiteral("info"), QStringLiteral("#7dcfff")).toString();
    const QString cStr = pal.value(QStringLiteral("success"), QStringLiteral("#9ece6a")).toString();
    const QString cKw = pal.value(QStringLiteral("warning"), QStringLiteral("#e0af68")).toString();
    const QString cMuted = pal.value(QStringLiteral("textMuted"), QStringLiteral("#8c97be")).toString();

    const QString k = kind.trimmed().toLower();
    QString highlighted;
    if (k == QLatin1StringView("vml")) {
        highlighted = highlightVmlSinglePass(source, cTag, cAttr, cStr, cKw, cMuted);
    } else if (k == QLatin1StringView("vss")) {
        highlighted = highlightVssSinglePass(source, cAttr, cStr, cKw, cMuted);
    } else if (k == QLatin1StringView("json")) {
        highlighted = highlightJsonSinglePass(source, cTag, cAttr, cStr, cKw);
    } else {
        appendHtmlEscaped(highlighted, source);
    }

    return QStringLiteral("<pre style=\"margin:0;white-space:pre;font-family:Menlo,monospace;\">%1</pre>")
        .arg(highlighted);
}

bool ShowcaseController::copySourceToClipboard(const QString& text) const {
    if (m_engine == nullptr) {
        return false;
    }
    const QString payload = QString::fromUtf8(
        QJsonDocument(QJsonObject{{QStringLiteral("text"), text}}).toJson(QJsonDocument::Compact));
    const QString result = m_engine->capabilities().invokeJson(
        QStringLiteral("fyre.clipboard"), QStringLiteral("writeText"), payload);
    return result.contains(QLatin1StringView("\"ok\":true"));
}

void ShowcaseController::syncDesktopNativeRoute() {
    if (m_session != nullptr && m_activeRoutePath == QLatin1StringView("/desktop-native")) {
        m_host->reload(static_cast<fyre::bridge::TabId>(m_session->tabId()));
    }
}

void ShowcaseController::syncGraphicsControls() {
    if (m_session == nullptr) {
        return;
    }
    const auto& store = m_session->store();
    QVector<RenderOp> ops;

    if (auto op = buildAttrOpForElement(store, u"gfx-picker", QStringLiteral("selection"), m_gfxRenderer)) {
        ops.append(*op);
    }
    if (auto op = buildAttrOpForElement(store, u"gfx-date", QStringLiteral("value"), m_gfxDate)) {
        ops.append(*op);
    }
    if (auto op = buildAttrOpForElement(store, u"gfx-color", QStringLiteral("value"), m_gfxColor)) {
        ops.append(*op);
    }
    if (auto op = buildAttrOpForElement(store, u"gfx-stepper", QStringLiteral("value"), QString::number(m_gfxWorkers))) {
        ops.append(*op);
    }
    const QString summary = QStringLiteral("renderer=%1 | date=%2 | swatch=%3 | workers=%4")
                                .arg(m_gfxRenderer, m_gfxDate, m_gfxColor)
                                .arg(m_gfxWorkers);
    if (auto op = buildTextOpForElement(store, u"gfx-controls-echo", summary)) {
        ops.append(*op);
    }
    if (!ops.isEmpty()) {
        m_host->emitOps(static_cast<fyre::bridge::TabId>(m_session->tabId()), ops);
    }
}

void ShowcaseController::syncControlsButtons() {
    if (m_session == nullptr) {
        return;
    }
    const auto& store = m_session->store();
    QVector<RenderOp> ops;

    if (auto op = buildTextOpForElement(
            store, u"ctrl-btn-badge", QStringLiteral("%1 CLICKS").arg(m_controlsBtnClicks))) {
        ops.append(*op);
    }
    const QString status = m_controlsBtnClicks > 0
        ? QStringLiteral("Last activated: %1 (%2 total)").arg(m_controlsLastBtn).arg(m_controlsBtnClicks)
        : QStringLiteral("Click any button variant to dispatch Activate.");
    if (auto op = buildTextOpForElement(store, u"ctrl-btn-status", status)) {
        ops.append(*op);
    }
    if (!ops.isEmpty()) {
        m_host->emitOps(static_cast<fyre::bridge::TabId>(m_session->tabId()), ops);
    }
}

void ShowcaseController::emitTextUpdate(QStringView elementId, const QString& newText) {
    if (m_session == nullptr) {
        return;
    }
    if (const auto op = buildTextOpForElement(m_session->store(), elementId, newText); op.has_value()) {
        m_host->emitOps(static_cast<fyre::bridge::TabId>(m_session->tabId()), {*op});
    }
}

void ShowcaseController::emitAttributeUpdate(
    QStringView elementId,
    const QString& attrName,
    const QString& attrValue) {
    if (m_session == nullptr) {
        return;
    }
    if (const auto op = buildAttrOpForElement(m_session->store(), elementId, attrName, attrValue); op.has_value()) {
        m_host->emitOps(static_cast<fyre::bridge::TabId>(m_session->tabId()), {*op});
    }
}

bool ShowcaseController::activateElementById(QStringView htmlId) {
    if (m_session == nullptr) {
        return false;
    }
    const FyreNode* node = m_session->store().findByElementId(htmlId);
    if (node == nullptr) {
        return false;
    }
    m_session->activate(static_cast<qulonglong>(node->id));
    return true;
}

bool ShowcaseController::editControlById(QStringView htmlId, const QString& kind, const QVariant& value) {
    if (m_session == nullptr) {
        return false;
    }
    const FyreNode* node = m_session->store().findByElementId(htmlId);
    if (node == nullptr) {
        return false;
    }
    m_session->editControl(static_cast<qulonglong>(node->id), kind, value);
    return true;
}

void ShowcaseController::syncCounterNodes() {
    if (m_session == nullptr) {
        return;
    }
    const auto& store = m_session->store();
    QVector<RenderOp> ops;

    if (auto op = buildAttrOpForElement(store, u"counter-animated", QStringLiteral("value"), QString::number(m_counterValue))) {
        ops.append(*op);
    }
    if (auto op = buildTextOpForElement(store, u"counter-value-text", QStringLiteral("Value: %1").arg(m_counterValue))) {
        ops.append(*op);
    }
    if (auto op = buildTextOpForElement(store, u"counter-ops-text", QString::number(m_counterOps))) {
        ops.append(*op);
    }
    const QString status = m_counterValue > 0 ? QStringLiteral("POSITIVE")
        : (m_counterValue < 0 ? QStringLiteral("NEGATIVE") : QStringLiteral("IDLE"));
    if (auto op = buildTextOpForElement(store, u"counter-status-badge", status)) {
        ops.append(*op);
    }
    if (!ops.isEmpty()) {
        m_host->emitOps(static_cast<fyre::bridge::TabId>(m_session->tabId()), ops);
    }
}

void ShowcaseController::syncVssDemoNodes() {
    if (m_session == nullptr) {
        return;
    }
    const auto& store = m_session->store();
    QStringList classes = {QStringLiteral("vss-showcase-card")};
    QStringList badges;
    if (m_vssCompact) {
        classes.append(QStringLiteral("compact"));
        badges.append(QStringLiteral("COMPACT"));
    }
    if (m_vssHighlight) {
        classes.append(QStringLiteral("highlight"));
        badges.append(QStringLiteral("HIGHLIGHT"));
    }
    if (m_vssResetDemo) {
        classes.append(QStringLiteral("reset-demo"));
        badges.append(QStringLiteral("RESET"));
    }

    QVector<RenderOp> ops;
    if (auto op = buildAttrOpForElement(store, u"vss-target-card", QStringLiteral("class"), classes.join(u' '))) {
        ops.append(*op);
    }
    const QString badgeLabel = badges.isEmpty() ? QStringLiteral("DEFAULT") : badges.join(QStringLiteral(" + "));
    if (auto op = buildTextOpForElement(store, u"vss-state-badge", badgeLabel)) {
        ops.append(*op);
    }
    if (!ops.isEmpty()) {
        m_host->emitOps(static_cast<fyre::bridge::TabId>(m_session->tabId()), ops);
    }
}

void ShowcaseController::syncFormSummary() {
    if (m_session == nullptr) {
        return;
    }
    const auto& store = m_session->store();
    QVector<RenderOp> ops;

    if (auto op = buildAttrOpForElement(store, u"form-name", QStringLiteral("value"), m_formName)) {
        ops.append(*op);
    }
    if (auto op = buildAttrOpForElement(store, u"form-pass", QStringLiteral("value"), m_formPassphrase)) {
        ops.append(*op);
    }
    if (auto op = buildAttrOpForElement(store, u"form-notes", QStringLiteral("value"), m_formNotes)) {
        ops.append(*op);
    }
    if (auto op = buildAttrOpForElement(store, u"form-layer-shell", QStringLiteral("checked"),
            m_formLayerShell ? QStringLiteral("true") : QStringLiteral("false"))) {
        ops.append(*op);
    }
    if (auto op = buildAttrOpForElement(store, u"form-reconnect", QStringLiteral("checked"),
            m_formAutoReconnect ? QStringLiteral("true") : QStringLiteral("false"))) {
        ops.append(*op);
    }
    if (auto op = buildAttrOpForElement(store, u"form-radio-tokyo", QStringLiteral("checked"),
            m_formPreset == QLatin1StringView("Tokyo Night") ? QStringLiteral("true") : QStringLiteral("false"))) {
        ops.append(*op);
    }
    if (auto op = buildAttrOpForElement(store, u"form-radio-cat", QStringLiteral("checked"),
            m_formPreset == QLatin1StringView("Catppuccin") ? QStringLiteral("true") : QStringLiteral("false"))) {
        ops.append(*op);
    }
    if (auto op = buildAttrOpForElement(store, u"form-radio-nord", QStringLiteral("checked"),
            m_formPreset == QLatin1StringView("Nord") ? QStringLiteral("true") : QStringLiteral("false"))) {
        ops.append(*op);
    }
    if (auto op = buildAttrOpForElement(store, u"form-opacity", QStringLiteral("value"), QString::number(m_formOpacity))) {
        ops.append(*op);
    }
    if (auto op = buildTextOpForElement(store, u"form-opacity-badge", QStringLiteral("%1%").arg(m_formOpacity))) {
        ops.append(*op);
    }
    if (auto op = buildAttrOpForElement(store, u"form-threads", QStringLiteral("value"), QString::number(m_formThreads))) {
        ops.append(*op);
    }

    const QString summary = QStringLiteral(
        "name=\"%1\" | pass=%2 chars | layerShell=%3 | autoReconnect=%4 | preset=%5 | opacity=%6% | threads=%7")
                                .arg(m_formName)
                                .arg(m_formPassphrase.size())
                                .arg(m_formLayerShell ? QStringLiteral("true") : QStringLiteral("false"))
                                .arg(m_formAutoReconnect ? QStringLiteral("true") : QStringLiteral("false"))
                                .arg(m_formPreset)
                                .arg(m_formOpacity)
                                .arg(m_formThreads);
    if (auto op = buildTextOpForElement(store, u"form-echo-code", summary)) {
        ops.append(*op);
    }

    if (!ops.isEmpty()) {
        m_host->emitOps(static_cast<fyre::bridge::TabId>(m_session->tabId()), ops);
    }
}

void ShowcaseController::syncIndicatorNodes() {
    if (m_session == nullptr) {
        return;
    }
    const auto& store = m_session->store();
    QVector<RenderOp> ops;

    const int pct = static_cast<int>(std::lround(m_progressValue * 100.0));
    if (auto op = buildAttrOpForElement(store, u"ind-progress-bar", QStringLiteral("value"), QString::number(m_progressValue, 'f', 2))) {
        ops.append(*op);
    }
    if (auto op = buildTextOpForElement(store, u"ind-progress-badge", QStringLiteral("%1%").arg(pct))) {
        ops.append(*op);
    }
    if (auto op = buildAttrOpForElement(store, u"ind-busy", QStringLiteral("running"),
            m_busyRunning ? QStringLiteral("true") : QStringLiteral("false"))) {
        ops.append(*op);
    }
    if (auto op = buildTextOpForElement(store, u"ind-busy-label",
            m_busyRunning ? QStringLiteral("Status: Running") : QStringLiteral("Status: Paused"))) {
        ops.append(*op);
    }
    if (auto op = buildTextOpForElement(store, u"ind-toggle-busy",
            m_busyRunning ? QStringLiteral("Pause") : QStringLiteral("Resume"))) {
        ops.append(*op);
    }
    if (!ops.isEmpty()) {
        m_host->emitOps(static_cast<fyre::bridge::TabId>(m_session->tabId()), ops);
    }
}

void ShowcaseController::syncCollectionFilter() {
    if (m_session == nullptr) {
        return;
    }
    const auto& store = m_session->store();
    QVector<RenderOp> ops;

    auto setTab = [&](QStringView id, bool checked) {
        if (auto op = buildAttrOpForElement(store, id, QStringLiteral("checked"),
                checked ? QStringLiteral("true") : QStringLiteral("false"))) {
            ops.append(*op);
        }
    };
    setTab(u"col-tab-all", m_collectionFilter == QLatin1StringView("all"));
    setTab(u"col-tab-layout", m_collectionFilter == QLatin1StringView("layout"));
    setTab(u"col-tab-controls", m_collectionFilter == QLatin1StringView("controls"));
    setTab(u"col-tab-media", m_collectionFilter == QLatin1StringView("media"));

    const QVector<std::pair<QString, QString>> items = {
        {QStringLiteral("col-item-1"), QStringLiteral("layout")},
        {QStringLiteral("col-item-2"), QStringLiteral("layout")},
        {QStringLiteral("col-item-3"), QStringLiteral("controls")},
        {QStringLiteral("col-item-4"), QStringLiteral("controls")},
        {QStringLiteral("col-item-5"), QStringLiteral("media")},
        {QStringLiteral("col-item-6"), QStringLiteral("media")},
    };

    int visibleCount = 0;
    for (const auto& [id, cat] : items) {
        const bool show = (m_collectionFilter == QLatin1StringView("all") || m_collectionFilter == cat);
        if (show) {
            ++visibleCount;
        }
        if (auto op = buildAttrOpForElement(store, id, QStringLiteral("style"),
                show ? QStringLiteral("visible(true);") : QStringLiteral("visible(false);"))) {
            ops.append(*op);
        }
    }

    if (auto op = buildTextOpForElement(store, u"col-count-badge", QStringLiteral("%1 ITEMS").arg(visibleCount))) {
        ops.append(*op);
    }

    if (!ops.isEmpty()) {
        m_host->emitOps(static_cast<fyre::bridge::TabId>(m_session->tabId()), ops);
    }
}

void ShowcaseController::syncAnimationNodes() {
    if (m_session == nullptr) {
        return;
    }
    const auto& store = m_session->store();
    QVector<RenderOp> ops;

    const QString targetX = m_raceActive ? QStringLiteral("1.0") : QStringLiteral("0.0");
    if (auto op = buildAttrOpForElement(store, u"anim-box-spring", QStringLiteral("offsetX"), targetX)) {
        ops.append(*op);
    }
    if (auto op = buildAttrOpForElement(store, u"anim-box-cubic", QStringLiteral("offsetX"), targetX)) {
        ops.append(*op);
    }
    if (auto op = buildAttrOpForElement(store, u"anim-box-linear", QStringLiteral("offsetX"), targetX)) {
        ops.append(*op);
    }
    if (auto op = buildTextOpForElement(store, u"anim-race-toggle",
            m_raceActive ? QStringLiteral("Reset Race") : QStringLiteral("Run Race"))) {
        ops.append(*op);
    }
    if (auto op = buildAttrOpForElement(store, u"anim-phase", QStringLiteral("running"),
            m_phaseRunning ? QStringLiteral("true") : QStringLiteral("false"))) {
        ops.append(*op);
    }
    if (auto op = buildTextOpForElement(store, u"anim-phase-toggle",
            m_phaseRunning ? QStringLiteral("Pause Loop") : QStringLiteral("Resume Loop"))) {
        ops.append(*op);
    }
    if (auto op = buildAttrOpForElement(store, u"anim-counter", QStringLiteral("value"), QString::number(m_animCounterVal))) {
        ops.append(*op);
    }
    if (auto op = buildAttrOpForElement(store, u"anim-flip-box", QStringLiteral("targetRotation"),
            m_cardFlipped ? QStringLiteral("180") : QStringLiteral("0"))) {
        ops.append(*op);
    }
    if (auto op = buildAttrOpForElement(store, u"anim-flip-box", QStringLiteral("targetScale"),
            m_cardFlipped ? QStringLiteral("1.12") : QStringLiteral("1.0"))) {
        ops.append(*op);
    }
    if (auto op = buildAttrOpForElement(store, u"anim-drawer", QStringLiteral("shown"),
            m_drawerExpanded ? QStringLiteral("true") : QStringLiteral("false"))) {
        ops.append(*op);
    }
    if (auto op = buildTextOpForElement(store, u"anim-drawer-toggle",
            m_drawerExpanded ? QStringLiteral("Collapse") : QStringLiteral("Expand"))) {
        ops.append(*op);
    }

    if (!ops.isEmpty()) {
        m_host->emitOps(static_cast<fyre::bridge::TabId>(m_session->tabId()), ops);
    }
}

void ShowcaseController::syncResiliencyFeed() {
    if (m_session == nullptr) {
        return;
    }
    const auto& diags = m_session->store().diagnostics();
    QStringList lines;
    lines.reserve(diags.size());
    for (const auto& d : diags) {
        lines.append(QStringLiteral("[%1] %2: %3")
                         .arg(fyre::bridge::toWireString(d.severity).toUpper(), d.code, d.message));
    }
    const QString logText = lines.isEmpty() ? QStringLiteral("No diagnostics recorded.") : lines.join(u'\n');
    const QString badgeText = QStringLiteral("%1 DIAGNOSTICS").arg(diags.size());

    QVector<RenderOp> ops;
    if (auto op = buildTextOpForElement(m_session->store(), u"res-diag-badge", badgeText)) {
        ops.append(*op);
    }
    if (auto op = buildAttrOpForElement(m_session->store(), u"res-diag-badge", QStringLiteral("variant"),
            diags.isEmpty() ? QStringLiteral("success") : QStringLiteral("warning"))) {
        ops.append(*op);
    }
    if (auto op = buildTextOpForElement(m_session->store(), u"res-diag-log", logText)) {
        ops.append(*op);
    }
    if (!ops.isEmpty()) {
        m_host->emitOps(static_cast<fyre::bridge::TabId>(m_session->tabId()), ops);
    }
}

void ShowcaseController::runBenchmarkBurst() {
    if (m_session == nullptr) {
        return;
    }
    const auto tabId = static_cast<fyre::bridge::TabId>(m_session->tabId());
    ++m_benchRuns;

    // 10 commits x 20 atomic SetText ops = 200 live RenderCommit ops across 20 rows!
    QVector<double> commitDurationsMs;
    commitDurationsMs.reserve(10);

    QElapsedTimer totalTimer;
    totalTimer.start();

    for (int wave = 1; wave <= 10; ++wave) {
        QVector<RenderOp> ops;
        ops.reserve(20);
        for (int row = 0; row < 20; ++row) {
            const QString id = QStringLiteral("bench-row-%1").arg(row);
            const int totalMut = (m_benchRuns - 1) * 10 + wave;
            const QString text = QStringLiteral("Row %1 — run #%2, wave %3/10 (%4 atomic SetText ops)")
                                     .arg(row + 1)
                                     .arg(m_benchRuns)
                                     .arg(wave)
                                     .arg(totalMut);
            if (auto op = buildTextOpForElement(m_session->store(), id, text)) {
                ops.append(*op);
            }
        }
        QElapsedTimer waveTimer;
        waveTimer.start();
        m_host->emitOps(tabId, ops);
        commitDurationsMs.append(static_cast<double>(waveTimer.nsecsElapsed()) / 1'000'000.0);
    }

    m_benchTotalMs = static_cast<double>(totalTimer.nsecsElapsed()) / 1'000'000.0;
    std::sort(commitDurationsMs.begin(), commitDurationsMs.end());
    m_benchP50Ms = commitDurationsMs[commitDurationsMs.size() / 2];
    m_benchP95Ms = commitDurationsMs[static_cast<qsizetype>(std::min<qsizetype>(
        commitDurationsMs.size() - 1,
        static_cast<qsizetype>(std::ceil(static_cast<double>(commitDurationsMs.size()) * 0.95)) - 1))];

    QVector<RenderOp> summaryOps;
    if (auto op = buildTextOpForElement(m_session->store(), u"bench-p50", QStringLiteral("%1 ms").arg(m_benchP50Ms, 0, 'f', 2))) {
        summaryOps.append(*op);
    }
    if (auto op = buildTextOpForElement(m_session->store(), u"bench-p95", QStringLiteral("%1 ms").arg(m_benchP95Ms, 0, 'f', 2))) {
        summaryOps.append(*op);
    }
    if (auto op = buildTextOpForElement(m_session->store(), u"bench-total", QStringLiteral("%1 ms").arg(m_benchTotalMs, 0, 'f', 2))) {
        summaryOps.append(*op);
    }
    if (!summaryOps.isEmpty()) {
        m_host->emitOps(tabId, summaryOps);
    }

    emit benchmarkChanged();
}

void ShowcaseController::handleLifecycleAction(const QString& action) {
    if (m_session == nullptr) {
        return;
    }
    const auto tabId = static_cast<fyre::bridge::TabId>(m_session->tabId());

    if (action == QLatin1StringView("retry") || action == QLatin1StringView("reload")) {
        setSimulatedOffline(false);
        m_host->clearAllSimulatedStatusOverrides();
        m_host->navigate(tabId, QStringLiteral("/lifecycle"));
        emitTextUpdate(u"lifecycle-status-badge", QStringLiteral("RECOVERED"));
        emitTextUpdate(u"lifecycle-detail-text", QStringLiteral("Local Retry succeeded — restored online /lifecycle cleanly."));
    } else if (action == QLatin1StringView("back")) {
        setSimulatedOffline(false);
        m_host->clearAllSimulatedStatusOverrides();
        if (m_host->canGoBack(tabId)) {
            m_host->goBack(tabId);
            const QString afterBack = m_host->currentPath(tabId);
            if (afterBack == QLatin1StringView("/lifecycle/error-503")
                || afterBack == QLatin1StringView("/lifecycle/uncached")) {
                m_host->navigate(tabId, QStringLiteral("/lifecycle"));
            }
        } else {
            m_host->navigate(tabId, QStringLiteral("/lifecycle"));
        }
    } else if (action == QLatin1StringView("dismiss")) {
        setSimulatedOffline(false);
        m_host->clearAllSimulatedStatusOverrides();
        const QString curPath = m_host->currentPath(tabId);
        const bool isBrokenOrFallback =
            curPath == QLatin1StringView("/lifecycle/error-503")
            || curPath == QLatin1StringView("/lifecycle/uncached")
            || m_host->lastLifecycleTemplate(tabId).has_value();
        if (isBrokenOrFallback) {
            if (m_host->canGoBack(tabId)) {
                m_host->goBack(tabId);
                const QString afterBack = m_host->currentPath(tabId);
                if (afterBack == QLatin1StringView("/lifecycle/error-503")
                    || afterBack == QLatin1StringView("/lifecycle/uncached")) {
                    m_host->navigate(tabId, QStringLiteral("/lifecycle"));
                }
            } else {
                m_host->navigate(tabId, QStringLiteral("/lifecycle"));
            }
        } else {
            m_host->reload(tabId);
        }
    }
}

void ShowcaseController::handleInputEvent(const InputEvent& event) {
    if (m_session == nullptr) {
        return;
    }
    const FyreNode* node = m_session->store().node(event.nodeId);
    if (node == nullptr) {
        return;
    }
    const QString htmlId = node->attributes.value(QStringLiteral("id"));
    const auto tabId = static_cast<fyre::bridge::TabId>(m_session->tabId());

    if (event.kind == InputEvent::Kind::CustomEvent) {
        if (htmlId == QLatin1StringView("nav-modal") && event.eventName == QLatin1StringView("close")) {
            m_navModalOpen = false;
            emitAttributeUpdate(u"nav-modal", QStringLiteral("open"), QStringLiteral("false"));
        }
        return;
    }

    if (event.kind == InputEvent::Kind::EditControl && event.controlState.has_value()) {
        if (htmlId == QLatin1StringView("form-name")) {
            m_formName = event.controlState->textValue().value_or(QString{});
            syncFormSummary();
        } else if (htmlId == QLatin1StringView("form-pass")) {
            m_formPassphrase = event.controlState->textValue().value_or(QString{});
            syncFormSummary();
        } else if (htmlId == QLatin1StringView("form-notes")) {
            m_formNotes = event.controlState->textValue().value_or(QString{});
            syncFormSummary();
        } else if (htmlId == QLatin1StringView("form-layer-shell")) {
            m_formLayerShell = event.controlState->boolValue().value_or(false);
            syncFormSummary();
        } else if (htmlId == QLatin1StringView("form-reconnect")) {
            m_formAutoReconnect = event.controlState->boolValue().value_or(false);
            syncFormSummary();
        } else if (htmlId == QLatin1StringView("form-radio-tokyo")) {
            m_formPreset = QStringLiteral("Tokyo Night");
            syncFormSummary();
        } else if (htmlId == QLatin1StringView("form-radio-cat")) {
            m_formPreset = QStringLiteral("Catppuccin");
            syncFormSummary();
        } else if (htmlId == QLatin1StringView("form-radio-nord")) {
            m_formPreset = QStringLiteral("Nord");
            syncFormSummary();
        } else if (htmlId == QLatin1StringView("form-opacity")) {
            m_formOpacity = static_cast<int>(std::lround(event.controlState->numberValue().value_or(92.0)));
            syncFormSummary();
        } else if (htmlId == QLatin1StringView("form-threads")) {
            m_formThreads = static_cast<int>(std::lround(event.controlState->numberValue().value_or(4.0)));
            syncFormSummary();
        } else if (htmlId == QLatin1StringView("gfx-picker")) {
            m_gfxRenderer = event.controlState->textValue().value_or(m_gfxRenderer);
            syncGraphicsControls();
        } else if (htmlId == QLatin1StringView("gfx-date")) {
            m_gfxDate = event.controlState->textValue().value_or(m_gfxDate);
            syncGraphicsControls();
        } else if (htmlId == QLatin1StringView("gfx-color")) {
            m_gfxColor = event.controlState->textValue().value_or(m_gfxColor);
            syncGraphicsControls();
        } else if (htmlId == QLatin1StringView("gfx-stepper")) {
            m_gfxWorkers = std::clamp(
                static_cast<int>(std::lround(event.controlState->numberValue().value_or(4.0))),
                1,
                16);
            syncGraphicsControls();
        }
        return;
    }

    if (event.kind != InputEvent::Kind::Activate) {
        return;
    }

    // --- 1. /counter ---
    if (htmlId == QLatin1StringView("counter-inc-1")) {
        m_counterValue += 1;
        m_counterOps += 4;
        syncCounterNodes();
    } else if (htmlId == QLatin1StringView("counter-inc-10")) {
        m_counterValue += 10;
        m_counterOps += 4;
        syncCounterNodes();
    } else if (htmlId == QLatin1StringView("counter-dec-1")) {
        m_counterValue -= 1;
        m_counterOps += 4;
        syncCounterNodes();
    } else if (htmlId == QLatin1StringView("counter-dec-10")) {
        m_counterValue -= 10;
        m_counterOps += 4;
        syncCounterNodes();
    } else if (htmlId == QLatin1StringView("counter-reset")) {
        m_counterValue = 0;
        m_counterOps += 4;
        syncCounterNodes();
    }
    // --- 2. /desktop-native ---
    else if (htmlId.startsWith(QLatin1StringView("target-"))) {
        setTargetPlatform(htmlId.mid(7));
    }
    // --- 3. /vss ---
    else if (htmlId == QLatin1StringView("vss-toggle-compact")) {
        m_vssCompact = !m_vssCompact;
        syncVssDemoNodes();
    } else if (htmlId == QLatin1StringView("vss-toggle-highlight")) {
        m_vssHighlight = !m_vssHighlight;
        syncVssDemoNodes();
    } else if (htmlId == QLatin1StringView("vss-toggle-reset")) {
        m_vssResetDemo = !m_vssResetDemo;
        syncVssDemoNodes();
    } else if (htmlId == QLatin1StringView("vss-cycle-theme")) {
        static const QStringList kCycle = {
            QStringLiteral("tokyo-night"),
            QStringLiteral("catppuccin"),
            QStringLiteral("nord"),
            QStringLiteral("gruvbox"),
            QStringLiteral("everforest"),
            QStringLiteral("system-light"),
        };
        const int idx = kCycle.indexOf(themeId());
        setTheme(kCycle[(idx + 1) % kCycle.size()]);
    }
    // --- 4. /typography ---
    else if (htmlId == QLatin1StringView("font-register-editorial")) {
        FontFaceDescriptor desc;
        desc.family = QStringLiteral("FyreEditorialSerif");
        desc.src = QStringLiteral("system://Georgia");
        m_engine->fontRegistry().registerFromDescriptor(desc);
        emitAttributeUpdate(u"font-sample-text", QStringLiteral("style"),
            QStringLiteral("fontFamily('FyreEditorialSerif'); fontSize(16); fontItalic(true);"));
        emitTextUpdate(u"font-registry-badge",
            QStringLiteral("LOADED: %1").arg(m_engine->fontRegistry().loadedCount()));
    } else if (htmlId == QLatin1StringView("font-clear-all")) {
        m_engine->fontRegistry().clearRemoteFonts();
        emitAttributeUpdate(u"font-sample-text", QStringLiteral("style"), QStringLiteral("fontSize(15);"));
        emitTextUpdate(u"font-registry-badge", QStringLiteral("LOADED: 0"));
    }
    // --- 5. /controls ---
    else if (htmlId == QLatin1StringView("ctrl-btn-primary")) {
        ++m_controlsBtnClicks;
        m_controlsLastBtn = QStringLiteral("Primary Button");
        syncControlsButtons();
    } else if (htmlId == QLatin1StringView("ctrl-btn-tonal")) {
        ++m_controlsBtnClicks;
        m_controlsLastBtn = QStringLiteral("Tonal Button");
        syncControlsButtons();
    } else if (htmlId == QLatin1StringView("ctrl-btn-outlined")) {
        ++m_controlsBtnClicks;
        m_controlsLastBtn = QStringLiteral("Outlined Button");
        syncControlsButtons();
    } else if (htmlId == QLatin1StringView("ctrl-btn-text")) {
        ++m_controlsBtnClicks;
        m_controlsLastBtn = QStringLiteral("Text Button");
        syncControlsButtons();
    } else if (htmlId == QLatin1StringView("ctrl-btn-icon")) {
        ++m_controlsBtnClicks;
        m_controlsLastBtn = QStringLiteral("Icon Button");
        syncControlsButtons();
    } else if (htmlId == QLatin1StringView("controls-open-alert")) {
        m_host->requestDialog(
            tabId,
            DialogKind::Alert,
            QStringLiteral("Omarchy Runtime Ready"),
            QStringLiteral("Fyre Qt Quick 6.12 bridge is connected over text/qt+vml with zero warnings."),
            {},
            QStringLiteral("Got it"),
            {},
            [this](const DialogResponse& r) {
                m_controlsDialogResult = r.accepted ? QStringLiteral("Alert acknowledged.") : QStringLiteral("Alert dismissed.");
                emitTextUpdate(u"controls-dialog-result", m_controlsDialogResult);
            });
    } else if (htmlId == QLatin1StringView("controls-open-confirm")) {
        m_host->requestDialog(
            tabId,
            DialogKind::Confirm,
            QStringLiteral("Reload Workspace Stylesheet?"),
            QStringLiteral("This will re-evaluate all @media rules and interned VSS modifiers across open tabs."),
            {},
            QStringLiteral("Reload"),
            QStringLiteral("Cancel"),
            [this](const DialogResponse& r) {
                m_controlsDialogResult = r.accepted ? QStringLiteral("Confirmed: Reload approved.") : QStringLiteral("Cancelled by user.");
                emitTextUpdate(u"controls-dialog-result", m_controlsDialogResult);
            });
    } else if (htmlId == QLatin1StringView("controls-open-prompt")) {
        m_host->requestDialog(
            tabId,
            DialogKind::Prompt,
            QStringLiteral("Rename Hyprland Workspace"),
            QStringLiteral("Enter a custom label for the active Fyre Qt workspace:"),
            QStringLiteral("fyre-dev"),
            QStringLiteral("Save"),
            QStringLiteral("Cancel"),
            [this](const DialogResponse& r) {
                m_controlsDialogResult = r.accepted
                    ? QStringLiteral("Prompt saved: \"%1\"").arg(r.inputText.value_or(QString{}))
                    : QStringLiteral("Prompt cancelled.");
                emitTextUpdate(u"controls-dialog-result", m_controlsDialogResult);
            });
    }
    // --- 6. /forms ---
    else if (htmlId == QLatin1StringView("form-reset")) {
        m_formName = QStringLiteral("Ada Lovelace");
        m_formPassphrase = QStringLiteral("omarchy-4");
        m_formNotes = QStringLiteral("Native Qt Quick over Hyprland Wayland.");
        m_formLayerShell = true;
        m_formAutoReconnect = true;
        m_formPreset = QStringLiteral("Tokyo Night");
        m_formOpacity = 92;
        m_formThreads = 4;
        syncFormSummary();
    }
    // --- 7. /indicators ---
    else if (htmlId == QLatin1StringView("ind-step-down")) {
        m_progressValue = std::max(0.0, m_progressValue - 0.10);
        syncIndicatorNodes();
    } else if (htmlId == QLatin1StringView("ind-step-up")) {
        m_progressValue = std::min(1.0, m_progressValue + 0.10);
        syncIndicatorNodes();
    } else if (htmlId == QLatin1StringView("ind-complete")) {
        m_progressValue = 1.0;
        syncIndicatorNodes();
    } else if (htmlId == QLatin1StringView("ind-reset")) {
        m_progressValue = 0.0;
        syncIndicatorNodes();
    } else if (htmlId == QLatin1StringView("ind-toggle-busy")) {
        m_busyRunning = !m_busyRunning;
        syncIndicatorNodes();
    }
    // --- 9. /collections ---
    else if (htmlId == QLatin1StringView("col-tab-all")) {
        m_collectionFilter = QStringLiteral("all");
        syncCollectionFilter();
    } else if (htmlId == QLatin1StringView("col-tab-layout")) {
        m_collectionFilter = QStringLiteral("layout");
        syncCollectionFilter();
    } else if (htmlId == QLatin1StringView("col-tab-controls")) {
        m_collectionFilter = QStringLiteral("controls");
        syncCollectionFilter();
    } else if (htmlId == QLatin1StringView("col-tab-media")) {
        m_collectionFilter = QStringLiteral("media");
        syncCollectionFilter();
    }
    // --- 10. /animations ---
    else if (htmlId == QLatin1StringView("anim-race-toggle")) {
        m_raceActive = !m_raceActive;
        syncAnimationNodes();
    } else if (htmlId == QLatin1StringView("anim-phase-toggle")) {
        m_phaseRunning = !m_phaseRunning;
        syncAnimationNodes();
    } else if (htmlId == QLatin1StringView("anim-counter-bump")) {
        m_animCounterVal += 250;
        syncAnimationNodes();
    } else if (htmlId == QLatin1StringView("anim-flip-btn")) {
        m_cardFlipped = !m_cardFlipped;
        syncAnimationNodes();
    } else if (htmlId == QLatin1StringView("anim-drawer-toggle")) {
        m_drawerExpanded = !m_drawerExpanded;
        syncAnimationNodes();
    }
    // --- 12. /navigation ---
    else if (htmlId == QLatin1StringView("nav-push-detail-1")) {
        m_host->navigate(tabId, QStringLiteral("/navigation/detail/1"));
    } else if (htmlId == QLatin1StringView("nav-push-detail-2")) {
        m_host->navigate(tabId, QStringLiteral("/navigation/detail/2"));
    } else if (htmlId == QLatin1StringView("nav-go-back")) {
        m_host->goBack(tabId);
    } else if (htmlId == QLatin1StringView("nav-pop-root")) {
        const QStringList hist = m_host->historyEntries(tabId);
        if (!hist.isEmpty() && hist.first() == QLatin1StringView("/navigation")) {
            m_host->popToRoot(tabId);
        } else {
            while (m_host->canGoBack(tabId)
                   && m_host->currentPath(tabId) != QLatin1StringView("/navigation")) {
                m_host->goBack(tabId);
            }
        }
    } else if (htmlId == QLatin1StringView("nav-open-modal")) {
        m_navModalOpen = true;
        emitAttributeUpdate(u"nav-modal", QStringLiteral("open"), QStringLiteral("true"));
    } else if (htmlId == QLatin1StringView("nav-close-modal")) {
        m_navModalOpen = false;
        emitAttributeUpdate(u"nav-modal", QStringLiteral("open"), QStringLiteral("false"));
    } else if (htmlId == QLatin1StringView("nav-open-confirm")) {
        m_host->requestDialog(
            tabId,
            DialogKind::Confirm,
            QStringLiteral("Leave Navigation Stack?"),
            QStringLiteral("Confirm dialogs layer cleanly above the active navigation stack."),
            {},
            QStringLiteral("Stay Here"),
            QStringLiteral("Cancel"));
    }
    // --- 13. /lifecycle ---
    else if (htmlId == QLatin1StringView("lc-go-online")) {
        setSimulatedOffline(false);
        m_host->clearAllSimulatedStatusOverrides();
        m_host->navigate(tabId, QStringLiteral("/lifecycle"));
        emitTextUpdate(u"lifecycle-status-badge", QStringLiteral("ONLINE"));
        emitTextUpdate(u"lifecycle-detail-text", QStringLiteral("Connection online — live documents streaming normally."));
    } else if (htmlId == QLatin1StringView("lc-offline-hit")) {
        setSimulatedOffline(true);
        m_host->reload(tabId);
        emitTextUpdate(u"lifecycle-status-badge", QStringLiteral("OFFLINE • CACHE HIT"));
        emitAttributeUpdate(u"lifecycle-status-badge", QStringLiteral("variant"), QStringLiteral("info"));
        emitTextUpdate(u"lifecycle-detail-text", QStringLiteral("Served /lifecycle directly from PWA offline cache with zero interruption!"));
    } else if (htmlId == QLatin1StringView("lc-offline-miss")) {
        setSimulatedOffline(true);
        m_host->navigate(tabId, QStringLiteral("/lifecycle/uncached"));
    } else if (htmlId == QLatin1StringView("lc-http-503")) {
        setSimulatedOffline(false);
        m_host->setSimulatedStatusOverride(QStringLiteral("/lifecycle/error-503"), 503);
        m_host->navigate(tabId, QStringLiteral("/lifecycle/error-503"));
    }
    // --- 14. /resiliency ---
    else if (htmlId == QLatin1StringView("res-inject-unknown")) {
        const FyreNode* sandbox = m_session->store().findByElementId(u"res-sandbox");
        if (sandbox != nullptr) {
            SubtreeNode bad;
            bad.id = m_nextDynamicNodeId++;
            bad.kind = NodeKind::Element;
            bad.tag = QStringLiteral("QuantumFluxWidget");
            SubtreeNode child;
            child.id = m_nextDynamicNodeId++;
            child.kind = NodeKind::Element;
            child.tag = QStringLiteral("Text");
            child.attributes.insert(QStringLiteral("text"), QStringLiteral("Child inside unknown tag still renders safely!"));
            bad.children.append(child);
            m_injectedFaultIds.append(bad.id);
            m_host->emitOps(tabId, {RenderOp::insertChild(sandbox->id, bad)});
            syncResiliencyFeed();
        }
    } else if (htmlId == QLatin1StringView("res-inject-casing")) {
        const FyreNode* sandbox = m_session->store().findByElementId(u"res-sandbox");
        if (sandbox != nullptr) {
            SubtreeNode typo;
            typo.id = m_nextDynamicNodeId++;
            typo.kind = NodeKind::Element;
            typo.tag = QStringLiteral("button");
            typo.attributes.insert(QStringLiteral("text"), QStringLiteral("Recovered <button> -> <Button>"));
            m_injectedFaultIds.append(typo.id);
            m_host->emitOps(tabId, {RenderOp::insertChild(sandbox->id, typo)});
            syncResiliencyFeed();
        }
    } else if (htmlId == QLatin1StringView("res-inject-modifier")) {
        const FyreNode* sandbox = m_session->store().findByElementId(u"res-sandbox");
        if (sandbox != nullptr) {
            SubtreeNode broken;
            broken.id = m_nextDynamicNodeId++;
            broken.kind = NodeKind::Element;
            broken.tag = QStringLiteral("Card");
            broken.attributes.insert(
                QStringLiteral("style"),
                QStringLiteral("bogusModifier(42); color(\"not-a-color\"); padding(12);"));
            SubtreeNode label;
            label.id = m_nextDynamicNodeId++;
            label.kind = NodeKind::Element;
            label.tag = QStringLiteral("Text");
            label.attributes.insert(QStringLiteral("text"), QStringLiteral("Card survived broken modifiers without crashing!"));
            broken.children.append(label);
            m_injectedFaultIds.append(broken.id);
            m_host->emitOps(tabId, {RenderOp::insertChild(sandbox->id, broken)});
            syncResiliencyFeed();
        }
    } else if (htmlId == QLatin1StringView("res-clear-faults")) {
        QVector<RenderOp> ops;
        for (NodeId fid : m_injectedFaultIds) {
            if (m_session->store().node(fid) != nullptr) {
                ops.append(RenderOp::removeNode(fid));
            }
        }
        m_injectedFaultIds.clear();
        if (!ops.isEmpty()) {
            m_host->emitOps(tabId, ops);
        }
        syncResiliencyFeed();
    }
    // --- 15. /benchmark ---
    else if (htmlId == QLatin1StringView("bench-run-btn")) {
        runBenchmarkBurst();
    }
}

} // namespace fyre::showcase
