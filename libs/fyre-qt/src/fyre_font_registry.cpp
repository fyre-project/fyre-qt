#include "fyre/qt/fyre_font_registry.h"

#include "fyre/qt/fyre_diagnostics.h"

#include <fyre/bridge/url_sanitizer.hpp>

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFontDatabase>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPointer>
#include <QSaveFile>
#include <QStandardPaths>
#include <QUrl>

#include <algorithm>
#include <limits>

namespace fyre::qt {

namespace {

int styleDistance(const QString& requested, const QString& candidate) {
    if (requested == candidate) {
        return 0;
    }
    if (requested == QLatin1StringView("italic")) {
        if (candidate == QLatin1StringView("oblique")) return 1;
        return 2;
    }
    if (requested == QLatin1StringView("oblique")) {
        if (candidate == QLatin1StringView("italic")) return 1;
        return 2;
    }
    if (candidate == QLatin1StringView("oblique")) return 1;
    return 2;
}

int cssFontsLevel4WeightRank(int desired, int candidate) {
    if (candidate == desired) {
        return 0;
    }
    if (desired >= 400 && desired <= 500) {
        if (candidate >= desired && candidate <= 500) {
            return (candidate - desired);
        }
        if (candidate < desired) {
            return 1000 + (desired - candidate);
        }
        return 2000 + (candidate - 500);
    }
    if (desired < 400) {
        if (candidate < desired) {
            return (desired - candidate);
        }
        return 1000 + (candidate - desired);
    }
    if (candidate > desired) {
        return (candidate - desired);
    }
    return 1000 + (desired - candidate);
}

bool hasSafeBundledResourcePath(const QString& src) {
    if (src.contains(QLatin1StringView("..")) || src.contains(QLatin1Char('\\')) || src.contains(QLatin1Char('\0'))) {
        return false;
    }
    return src.startsWith(QLatin1StringView("qrc:/"), Qt::CaseInsensitive)
        || src.startsWith(QLatin1StringView(":/"));
}

} // namespace

FyreFontRegistry::FyreFontRegistry(QObject* parent)
    : QObject(parent) {}

FyreFontRegistry::~FyreFontRegistry() {
    clearRemoteFonts();
}

void FyreFontRegistry::setDiskCacheDirectory(const QString& dirPath) {
    m_cacheDir = dirPath.trimmed();
}

QString FyreFontRegistry::diskCacheDirectory() const {
    if (!m_cacheDir.isEmpty()) {
        return m_cacheDir;
    }
    const QString base = QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
    if (base.isEmpty()) {
        return QDir::tempPath() + QStringLiteral("/fyre-fonts");
    }
    return base + QStringLiteral("/fyre-fonts");
}

void FyreFontRegistry::setRemoteFetcher(RemoteFetcher fetcher) {
    m_customFetcher = std::move(fetcher);
}

bool FyreFontRegistry::isUnsupportedWoffPayload(const QByteArray& fontBytes) {
    if (fontBytes.size() < 4) {
        return false;
    }
    return fontBytes.startsWith("wOFF") || fontBytes.startsWith("wOF2");
}

bool FyreFontRegistry::isAllowedFontSourceUrl(const QString& url) {
    const QString trimmed = url.trimmed();
    if (trimmed.isEmpty()) {
        return false;
    }
    if (hasSafeBundledResourcePath(trimmed)) {
        return true;
    }
    if (trimmed.startsWith(QLatin1StringView("system://"), Qt::CaseInsensitive)) {
        return !trimmed.contains(QLatin1StringView("..")) && !trimmed.contains(QLatin1Char('\0'));
    }
    return fyre::bridge::sanitizeUrl(toStdString(trimmed), fyre::bridge::UrlContext::Font).has_value();
}

QString FyreFontRegistry::cachedFilePathForUrl(const QString& url) const {
    const QByteArray hash = QCryptographicHash::hash(url.trimmed().toUtf8(), QCryptographicHash::Sha256).toHex();
    return QDir(diskCacheDirectory()).filePath(QString::fromLatin1(hash.left(32)) + QStringLiteral(".font"));
}

void FyreFontRegistry::writeFontToDiskCache(const QString& url, const QByteArray& bytes) const {
    if (url.trimmed().isEmpty() || bytes.isEmpty() || static_cast<qint64>(bytes.size()) > kMaxFontBytes) {
        return;
    }
    QDir().mkpath(diskCacheDirectory());
    QSaveFile f(cachedFilePathForUrl(url));
    if (f.open(QIODevice::WriteOnly)) {
        if (f.write(bytes) == bytes.size()) {
            f.commit();
        } else {
            f.cancelWriting();
        }
    }
}

QByteArray FyreFontRegistry::readFontFromDiskCache(const QString& url) const {
    QFile f(cachedFilePathForUrl(url));
    if (!f.exists() || f.size() > kMaxFontBytes || !f.open(QIODevice::ReadOnly)) {
        return {};
    }
    return f.read(kMaxFontBytes);
}

int FyreFontRegistry::parseWeightString(const QString& raw) {
    const QString s = raw.trimmed().toLower();
    if (s.isEmpty() || s == QLatin1StringView("normal") || s == QLatin1StringView("regular")) return 400;
    if (s == QLatin1StringView("thin")) return 100;
    if (s == QLatin1StringView("extralight") || s == QLatin1StringView("extra-light")) return 200;
    if (s == QLatin1StringView("light")) return 300;
    if (s == QLatin1StringView("medium")) return 500;
    if (s == QLatin1StringView("semibold") || s == QLatin1StringView("semi-bold") || s == QLatin1StringView("demibold")) return 600;
    if (s == QLatin1StringView("bold")) return 700;
    if (s == QLatin1StringView("extrabold") || s == QLatin1StringView("extra-bold")) return 800;
    if (s == QLatin1StringView("black") || s == QLatin1StringView("heavy")) return 900;
    bool ok = false;
    const int n = s.toInt(&ok);
    return (ok && n >= 100 && n <= 1000) ? n : 400;
}

QString FyreFontRegistry::normalizeStyleString(const QString& raw) {
    const QString s = raw.trimmed().toLower();
    if (s == QLatin1StringView("italic")) return QStringLiteral("italic");
    if (s == QLatin1StringView("oblique")) return QStringLiteral("oblique");
    return QStringLiteral("normal");
}

QString FyreFontRegistry::styleToString(fyre::bridge::FontStyle style) {
    switch (style) {
    case fyre::bridge::FontStyle::Italic:
        return QStringLiteral("italic");
    case fyre::bridge::FontStyle::Oblique:
        return QStringLiteral("oblique");
    case fyre::bridge::FontStyle::Normal:
        return QStringLiteral("normal");
    }
    return QStringLiteral("normal");
}

bool FyreFontRegistry::registerFontBytes(
    const QString& familyAlias,
    const QByteArray& fontBytes,
    int weight,
    const QString& style,
    const QString& sourceUrl,
    fyre::bridge::NodeId sourceNodeId) {
    const QString alias = familyAlias.trimmed();
    if (alias.isEmpty() || fontBytes.isEmpty() || static_cast<qint64>(fontBytes.size()) > kMaxFontBytes) {
        return false;
    }

    if (isUnsupportedWoffPayload(fontBytes)) {
        FyreDiagnostics::shared().emitDiagnostic(
            DiagnosticSeverity::Warning,
            DiagnosticCodes::kFontUnsupportedFormat,
            QStringLiteral("Unsupported WOFF/WOFF2 font binary for family '%1'; TTF/OTF/TTC required.").arg(alias),
            sourceNodeId != fyre::bridge::kInvalidNodeId ? std::optional(sourceNodeId) : std::nullopt);
        return false;
    }

    const int fontId = QFontDatabase::addApplicationFontFromData(fontBytes);
    if (fontId < 0) {
        FyreDiagnostics::shared().emitDiagnostic(
            DiagnosticSeverity::Warning,
            DiagnosticCodes::kFontLoadFailed,
            QStringLiteral("Failed to load font binary for family '%1' into QFontDatabase.").arg(alias),
            sourceNodeId != fyre::bridge::kInvalidNodeId ? std::optional(sourceNodeId) : std::nullopt);
        return false;
    }

    const QStringList families = QFontDatabase::applicationFontFamilies(fontId);
    if (families.isEmpty()) {
        QFontDatabase::removeApplicationFont(fontId);
        return false;
    }

    m_applicationFontIds.append(fontId);
    RegisteredFontFace face;
    face.familyAlias = alias;
    face.actualFamily = families.first();
    face.weight = std::clamp(weight, 100, 1000);
    face.style = normalizeStyleString(style);
    face.sourceUrl = sourceUrl;
    face.applicationFontId = fontId;

    auto& list = m_facesByAlias[alias];
    list.append(std::move(face));
    return true;
}

bool FyreFontRegistry::registerFontFile(
    const QString& familyAlias,
    const QString& filePath,
    int weight,
    const QString& style) {
    QString normalizedPath = filePath;
    if (normalizedPath.startsWith(QLatin1StringView("file://"), Qt::CaseInsensitive)) {
        normalizedPath = QUrl(normalizedPath).toLocalFile();
    }
    QFile file(normalizedPath);
    if (file.size() > kMaxFontBytes || !file.open(QIODevice::ReadOnly)) {
        return false;
    }
    return registerFontBytes(familyAlias, file.read(kMaxFontBytes), weight, style, filePath);
}

bool FyreFontRegistry::registerFamilyAlias(
    const QString& familyAlias,
    const QString& targetSystemFamily,
    int weight,
    const QString& style) {
    const QString alias = familyAlias.trimmed();
    const QString target = targetSystemFamily.trimmed();
    if (alias.isEmpty() || target.isEmpty()) {
        return false;
    }
    RegisteredFontFace face;
    face.familyAlias = alias;
    face.actualFamily = target;
    face.weight = std::clamp(weight, 100, 1000);
    face.style = normalizeStyleString(style);
    face.applicationFontId = -1;

    auto& list = m_facesByAlias[alias];
    for (auto& existing : list) {
        if (existing.weight == face.weight && existing.style == face.style) {
            existing.actualFamily = target;
            return true;
        }
    }
    list.append(std::move(face));
    return true;
}

void FyreFontRegistry::fetchRemoteFont(
    const QString& family,
    const QString& url,
    int weight,
    const QString& style,
    fyre::bridge::NodeId sourceNodeId) {
    const QString nodeIdStr = nodeIdToString(sourceNodeId);
    const QByteArray cached = readFontFromDiskCache(url);
    if (!cached.isEmpty()) {
        if (registerFontBytes(family, cached, weight, style, url, sourceNodeId)) {
            emit fontLoaded(family, nodeIdStr);
            return;
        }
    }

    QPointer<FyreFontRegistry> self(this);
    auto onComplete = [self, family, url, weight, style, sourceNodeId, nodeIdStr](
                          const QByteArray& bytes,
                          const QString& error) {
        if (!self) {
            return;
        }
        if (!error.isEmpty() || bytes.isEmpty()) {
            const QString msg = error.isEmpty() ? QStringLiteral("Empty font response") : error;
            FyreDiagnostics::shared().emitDiagnostic(
                DiagnosticSeverity::Warning,
                DiagnosticCodes::kFontLoadFailed,
                QStringLiteral("Font '%1' failed: %2").arg(family, msg),
                sourceNodeId != fyre::bridge::kInvalidNodeId ? std::optional(sourceNodeId) : std::nullopt);
            emit self->fontLoadFailed(family, msg, nodeIdStr);
            return;
        }
        if (static_cast<qint64>(bytes.size()) > kMaxFontBytes) {
            FyreDiagnostics::shared().emitDiagnostic(
                DiagnosticSeverity::Warning,
                DiagnosticCodes::kFontLoadFailed,
                QStringLiteral("Remote font '%1' exceeds 16 MiB size cap.").arg(family),
                sourceNodeId != fyre::bridge::kInvalidNodeId ? std::optional(sourceNodeId) : std::nullopt);
            emit self->fontLoadFailed(family, QStringLiteral("Remote font exceeds 16 MiB size cap"), nodeIdStr);
            return;
        }
        if (isUnsupportedWoffPayload(bytes)) {
            FyreDiagnostics::shared().emitDiagnostic(
                DiagnosticSeverity::Warning,
                DiagnosticCodes::kFontUnsupportedFormat,
                QStringLiteral("Unsupported WOFF/WOFF2 font format for '%1'.").arg(family),
                sourceNodeId != fyre::bridge::kInvalidNodeId ? std::optional(sourceNodeId) : std::nullopt);
            emit self->fontLoadFailed(family, QStringLiteral("Unsupported WOFF/WOFF2 font format"), nodeIdStr);
            return;
        }
        if (self->registerFontBytes(family, bytes, weight, style, url, sourceNodeId)) {
            self->writeFontToDiskCache(url, bytes);
            emit self->fontLoaded(family, nodeIdStr);
        } else {
            emit self->fontLoadFailed(family, QStringLiteral("Failed to load font binary into QFontDatabase"), nodeIdStr);
        }
    };

    if (m_customFetcher) {
        m_customFetcher(url, std::move(onComplete));
        return;
    }

    if (m_nam == nullptr) {
        m_nam = new QNetworkAccessManager(this);
    }
    const QUrl parsedUrl(url);
    if (!parsedUrl.isValid()) {
        emit fontLoadFailed(family, QStringLiteral("Invalid font URL"), nodeIdStr);
        return;
    }

    QNetworkRequest req(parsedUrl);
    req.setTransferTimeout(kTransferTimeoutMs);
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    QNetworkReply* reply = m_nam->get(req);
    auto oversized = std::make_shared<bool>(false);
    connect(reply, &QNetworkReply::downloadProgress, this, [reply, oversized](qint64 received, qint64 total) {
        if (received > kMaxFontBytes || (total > 0 && total > kMaxFontBytes)) {
            *oversized = true;
            reply->abort();
        }
    });
    connect(reply, &QNetworkReply::finished, this, [reply, oversized, onComplete = std::move(onComplete)]() mutable {
        reply->deleteLater();
        if (*oversized) {
            onComplete({}, QStringLiteral("Remote font exceeds 16 MiB size cap"));
            return;
        }
        if (reply->error() != QNetworkReply::NoError) {
            onComplete({}, reply->errorString());
            return;
        }
        onComplete(reply->read(kMaxFontBytes + 1), {});
    });
}

bool FyreFontRegistry::registerFromPayload(const fyre::bridge::FontFacePayload& payload) {
    const QString family = toQString(payload.family).trimmed();
    const QString src = payload.srcUrl.has_value() ? toQString(*payload.srcUrl).trimmed() : QString{};
    const fyre::bridge::NodeId sourceNodeId = payload.nodeId;
    const QString nodeIdStr = nodeIdToString(sourceNodeId);
    if (family.isEmpty()) {
        return false;
    }

    const int weight = std::clamp(static_cast<int>(payload.weight), 100, 1000);
    const QString style = styleToString(payload.style);

    // Direct raw binary SFNT bytes from CRANE_EVENT_FONT_FACE (SPEC §10.1)
    if (payload.fontBytes.has_value()) {
        const auto& vec = *payload.fontBytes;
        const QByteArray bytes(reinterpret_cast<const char*>(vec.data()), static_cast<qsizetype>(vec.size()));
        if (static_cast<qint64>(bytes.size()) > kMaxFontBytes) {
            FyreDiagnostics::shared().emitDiagnostic(
                DiagnosticSeverity::Warning,
                DiagnosticCodes::kFontLoadFailed,
                QStringLiteral("Inline binary font '%1' exceeds 16 MiB size cap.").arg(family),
                sourceNodeId != fyre::bridge::kInvalidNodeId ? std::optional(sourceNodeId) : std::nullopt);
            emit fontLoadFailed(family, QStringLiteral("Font binary exceeds 16 MiB cap"), nodeIdStr);
            return false;
        }
        if (isUnsupportedWoffPayload(bytes)) {
            FyreDiagnostics::shared().emitDiagnostic(
                DiagnosticSeverity::Warning,
                DiagnosticCodes::kFontUnsupportedFormat,
                QStringLiteral("Unsupported WOFF/WOFF2 font binary for '%1'.").arg(family),
                sourceNodeId != fyre::bridge::kInvalidNodeId ? std::optional(sourceNodeId) : std::nullopt);
            emit fontLoadFailed(family, QStringLiteral("Unsupported WOFF/WOFF2 font format"), nodeIdStr);
            return false;
        }
        if (registerFontBytes(family, bytes, weight, style, src, sourceNodeId)) {
            emit fontLoaded(family, nodeIdStr);
            return true;
        }
        emit fontLoadFailed(family, QStringLiteral("Invalid binary font data"), nodeIdStr);
        return false;
    }

    return registerFromAttributes(family, src, QString::number(weight), style, sourceNodeId);
}

bool FyreFontRegistry::registerFromAttributes(
    const QString& familyRaw,
    const QString& srcRaw,
    const QString& weightRaw,
    const QString& styleRaw,
    fyre::bridge::NodeId sourceNodeId) {
    const QString family = familyRaw.trimmed();
    const QString src = srcRaw.trimmed();
    const QString nodeIdStr = nodeIdToString(sourceNodeId);
    if (family.isEmpty()) {
        return false;
    }

    const int weight = parseWeightString(weightRaw);
    const QString style = normalizeStyleString(styleRaw);

    if (!src.isEmpty() && !isAllowedFontSourceUrl(src)) {
        FyreDiagnostics::shared().emitDiagnostic(
            DiagnosticSeverity::Warning,
            DiagnosticCodes::kFontLoadFailed,
            QStringLiteral("Blocked unsafe font URL '%1' for family '%2'.").arg(src, family),
            sourceNodeId != fyre::bridge::kInvalidNodeId ? std::optional(sourceNodeId) : std::nullopt);
        emit fontLoadFailed(family, QStringLiteral("Blocked unsafe font URL"), nodeIdStr);
        return false;
    }

    if (src.startsWith(QLatin1StringView("data:"), Qt::CaseInsensitive)) {
        const qsizetype base64Marker = src.indexOf(QLatin1StringView(";base64,"), 0, Qt::CaseInsensitive);
        if (base64Marker > 0) {
            const QByteArray b64 = src.mid(base64Marker + 8).toLatin1();
            if (static_cast<qint64>(b64.size()) > (kMaxFontBytes / 3) * 4 + 16) {
                emit fontLoadFailed(family, QStringLiteral("Data URI font exceeds 16 MiB cap"), nodeIdStr);
                return false;
            }
            const QByteArray decoded = QByteArray::fromBase64(b64);
            if (isUnsupportedWoffPayload(decoded)) {
                FyreDiagnostics::shared().emitDiagnostic(
                    DiagnosticSeverity::Warning,
                    DiagnosticCodes::kFontUnsupportedFormat,
                    QStringLiteral("Unsupported WOFF/WOFF2 data URI font for '%1'.").arg(family),
                    sourceNodeId != fyre::bridge::kInvalidNodeId ? std::optional(sourceNodeId) : std::nullopt);
                emit fontLoadFailed(family, QStringLiteral("Unsupported WOFF/WOFF2 font format"), nodeIdStr);
                return false;
            }
            const bool ok = registerFontBytes(family, decoded, weight, style, src, sourceNodeId);
            if (ok) {
                emit fontLoaded(family, nodeIdStr);
            } else {
                emit fontLoadFailed(family, QStringLiteral("Failed to decode data: font"), nodeIdStr);
            }
            return ok;
        }
        emit fontLoadFailed(family, QStringLiteral("Malformed data: font URL"), nodeIdStr);
        return false;
    }

    if (src.startsWith(QLatin1StringView("http://"), Qt::CaseInsensitive)
        || src.startsWith(QLatin1StringView("https://"), Qt::CaseInsensitive)) {
        fetchRemoteFont(family, src, weight, style, sourceNodeId);
        return true;
    }

    if (hasSafeBundledResourcePath(src)) {
        const QString resPath = src.startsWith(QLatin1StringView("qrc:/"), Qt::CaseInsensitive)
            ? src.mid(3)
            : src;
        if (registerFontFile(family, resPath, weight, style)) {
            emit fontLoaded(family, nodeIdStr);
            return true;
        }
        emit fontLoadFailed(family, QStringLiteral("Failed to load resource font"), nodeIdStr);
        return false;
    }

    if (src.startsWith(QLatin1StringView("system://"), Qt::CaseInsensitive)) {
        const bool ok = registerFamilyAlias(family, src.mid(9), weight, style);
        if (ok) {
            emit fontLoaded(family, nodeIdStr);
        }
        return ok;
    }

    if (!src.isEmpty()) {
        FyreDiagnostics::shared().emitDiagnostic(
            DiagnosticSeverity::Warning,
            DiagnosticCodes::kFontLoadFailed,
            QStringLiteral("Unsupported or unresolved font source '%1' for family '%2'.").arg(src, family),
            sourceNodeId != fyre::bridge::kInvalidNodeId ? std::optional(sourceNodeId) : std::nullopt);
        emit fontLoadFailed(family, QStringLiteral("Unsupported or unresolved font source"), nodeIdStr);
        return false;
    }

    if (isLoaded(family)) {
        return true;
    }

    if (family.contains(QLatin1StringView("Mono"), Qt::CaseInsensitive)
        || family.contains(QLatin1StringView("Code"), Qt::CaseInsensitive)) {
        const bool ok = registerFamilyAlias(family, QFontDatabase::systemFont(QFontDatabase::FixedFont).family(), weight, style);
        if (ok) emit fontLoaded(family, nodeIdStr);
        return ok;
    }
    if (family.contains(QLatin1StringView("Serif"), Qt::CaseInsensitive)
        || family.contains(QLatin1StringView("Editorial"), Qt::CaseInsensitive)) {
        const bool ok = registerFamilyAlias(family, QStringLiteral("Georgia"), weight, style);
        if (ok) emit fontLoaded(family, nodeIdStr);
        return ok;
    }

    const bool ok = registerFamilyAlias(family, QFontDatabase::systemFont(QFontDatabase::GeneralFont).family(), weight, style);
    if (ok) emit fontLoaded(family, nodeIdStr);
    return ok;
}

bool FyreFontRegistry::isLoaded(const QString& family) const {
    const auto it = m_facesByAlias.constFind(family.trimmed());
    return it != m_facesByAlias.cend() && !it->isEmpty();
}

std::optional<RegisteredFontFace> FyreFontRegistry::matchFontFace(
    const QString& requestedFamily,
    int requestedWeight,
    const QString& requestedStyle) const {
    const auto it = m_facesByAlias.constFind(requestedFamily.trimmed());
    if (it == m_facesByAlias.cend() || it->isEmpty()) {
        return std::nullopt;
    }
    const QString normStyle = normalizeStyleString(requestedStyle);
    const int desiredWeight = std::clamp(requestedWeight, 100, 1000);

    const RegisteredFontFace* best = nullptr;
    int bestStyleScore = std::numeric_limits<int>::max();
    int bestWeightScore = std::numeric_limits<int>::max();

    for (const RegisteredFontFace& face : it.value()) {
        const int sDist = styleDistance(normStyle, face.style);
        const int wDist = cssFontsLevel4WeightRank(desiredWeight, face.weight);
        if (sDist < bestStyleScore || (sDist == bestStyleScore && wDist < bestWeightScore)) {
            best = &face;
            bestStyleScore = sDist;
            bestWeightScore = wDist;
        }
    }
    return best != nullptr ? std::optional<RegisteredFontFace>(*best) : std::nullopt;
}

QString FyreFontRegistry::resolveFamily(
    const QString& requestedFamily,
    int requestedWeight,
    const QString& requestedStyle) const {
    if (const auto match = matchFontFace(requestedFamily, requestedWeight, requestedStyle); match.has_value()) {
        return match->actualFamily;
    }
    return requestedFamily.trimmed();
}

QStringList FyreFontRegistry::loadedFamilies() const {
    QStringList out = m_facesByAlias.keys();
    out.sort(Qt::CaseInsensitive);
    return out;
}

int FyreFontRegistry::loadedCount() const {
    return static_cast<int>(m_facesByAlias.size());
}

void FyreFontRegistry::clearRemoteFonts() {
    for (int id : m_applicationFontIds) {
        QFontDatabase::removeApplicationFont(id);
    }
    m_applicationFontIds.clear();
    m_facesByAlias.clear();
}

} // namespace fyre::qt
