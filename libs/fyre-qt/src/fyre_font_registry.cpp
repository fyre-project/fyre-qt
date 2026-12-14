#include "fyre/qt/fyre_font_registry.h"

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
#include <cmath>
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
    // requested == "normal"
    if (candidate == QLatin1StringView("oblique")) return 1;
    return 2;
}

// CSS Fonts Level 4 §5.2 font-weight matching distance metric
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
    // desired > 500
    if (candidate > desired) {
        return (candidate - desired);
    }
    return 1000 + (desired - candidate);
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

QString FyreFontRegistry::cachedFilePathForUrl(const QString& url) const {
    const QByteArray hash = QCryptographicHash::hash(url.trimmed().toUtf8(), QCryptographicHash::Sha256).toHex();
    return QDir(diskCacheDirectory()).filePath(QString::fromLatin1(hash.left(24)) + QStringLiteral(".font"));
}

void FyreFontRegistry::writeFontToDiskCache(const QString& url, const QByteArray& bytes) const {
    if (url.trimmed().isEmpty() || bytes.isEmpty()) {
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

bool FyreFontRegistry::registerFontBytes(
    const QString& familyAlias,
    const QByteArray& fontBytes,
    int weight,
    const QString& style,
    const QString& sourceUrl) {
    const QString alias = familyAlias.trimmed();
    if (alias.isEmpty() || fontBytes.isEmpty() || static_cast<qint64>(fontBytes.size()) > kMaxFontBytes) {
        return false;
    }

    const int fontId = QFontDatabase::addApplicationFontFromData(fontBytes);
    if (fontId < 0) {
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
    // Check disk cache first
    const QByteArray cached = readFontFromDiskCache(url);
    if (!cached.isEmpty()) {
        if (registerFontBytes(family, cached, weight, style, url)) {
            emit fontLoaded(family, static_cast<qulonglong>(sourceNodeId));
            return;
        }
    }

    QPointer<FyreFontRegistry> self(this);
    auto onComplete = [self, family, url, weight, style, sourceNodeId](
                          const QByteArray& bytes,
                          const QString& error) {
        if (!self) {
            return;
        }
        if (!error.isEmpty() || bytes.isEmpty()) {
            emit self->fontLoadFailed(
                family,
                error.isEmpty() ? QStringLiteral("Empty font response") : error,
                static_cast<qulonglong>(sourceNodeId));
            return;
        }
        if (static_cast<qint64>(bytes.size()) > kMaxFontBytes) {
            emit self->fontLoadFailed(
                family,
                QStringLiteral("Remote font exceeds 8 MiB size cap"),
                static_cast<qulonglong>(sourceNodeId));
            return;
        }
        if (self->registerFontBytes(family, bytes, weight, style, url)) {
            self->writeFontToDiskCache(url, bytes);
            emit self->fontLoaded(family, static_cast<qulonglong>(sourceNodeId));
        } else {
            emit self->fontLoadFailed(
                family,
                QStringLiteral("Failed to load font binary into QFontDatabase"),
                static_cast<qulonglong>(sourceNodeId));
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
        emit fontLoadFailed(family, QStringLiteral("Invalid font URL"), static_cast<qulonglong>(sourceNodeId));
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
            onComplete({}, QStringLiteral("Remote font exceeds 8 MiB size cap"));
            return;
        }
        if (reply->error() != QNetworkReply::NoError) {
            onComplete({}, reply->errorString());
            return;
        }
        onComplete(reply->read(kMaxFontBytes + 1), {});
    });
}

bool FyreFontRegistry::registerFromDescriptor(
    const fyre::bridge::FontFaceDescriptor& descriptor,
    fyre::bridge::NodeId sourceNodeId) {
    const QString family = descriptor.family.trimmed();
    const QString src = descriptor.src.trimmed();
    if (family.isEmpty()) {
        return false;
    }

    const int weight = parseWeightString(descriptor.weight);
    const QString style = normalizeStyleString(descriptor.style);

    if (descriptor.inlineData.has_value() && !descriptor.inlineData->isEmpty()) {
        const QByteArray decoded = QByteArray::fromBase64(descriptor.inlineData->toLatin1());
        if (registerFontBytes(family, decoded, weight, style, src)) {
            emit fontLoaded(family, static_cast<qulonglong>(sourceNodeId));
            return true;
        }
        emit fontLoadFailed(family, QStringLiteral("Invalid inline base64 font data"), static_cast<qulonglong>(sourceNodeId));
        return false;
    }

    if (src.startsWith(QLatin1StringView("data:"), Qt::CaseInsensitive)) {
        const qsizetype base64Marker = src.indexOf(QLatin1StringView(";base64,"), 0, Qt::CaseInsensitive);
        if (base64Marker > 0) {
            const QByteArray decoded = QByteArray::fromBase64(src.mid(base64Marker + 8).toLatin1());
            const bool ok = registerFontBytes(family, decoded, weight, style, src);
            if (ok) {
                emit fontLoaded(family, static_cast<qulonglong>(sourceNodeId));
            } else {
                emit fontLoadFailed(family, QStringLiteral("Failed to decode data: font"), static_cast<qulonglong>(sourceNodeId));
            }
            return ok;
        }
    }

    if (src.startsWith(QLatin1StringView("http://"), Qt::CaseInsensitive)
        || src.startsWith(QLatin1StringView("https://"), Qt::CaseInsensitive)) {
        fetchRemoteFont(family, src, weight, style, sourceNodeId);
        return true;
    }

    if (src.startsWith(QLatin1StringView("file://"), Qt::CaseInsensitive)
        || src.startsWith(u'/')) {
        emit fontLoadFailed(
            family,
            QStringLiteral("Blocked unsafe local filesystem font URL '%1'").arg(src),
            static_cast<qulonglong>(sourceNodeId));
        return false;
    }

    if (src.startsWith(QLatin1StringView("qrc:/"), Qt::CaseInsensitive)
        || src.startsWith(QLatin1StringView(":/"))) {
        const QString resPath = src.startsWith(QLatin1StringView("qrc:/"), Qt::CaseInsensitive)
            ? src.mid(3)
            : src;
        if (registerFontFile(family, resPath, weight, style)) {
            emit fontLoaded(family, static_cast<qulonglong>(sourceNodeId));
            return true;
        }
        emit fontLoadFailed(family, QStringLiteral("Failed to load resource font"), static_cast<qulonglong>(sourceNodeId));
        return false;
    }

    if (src.startsWith(QLatin1StringView("system://"), Qt::CaseInsensitive)) {
        const bool ok = registerFamilyAlias(family, src.mid(9), weight, style);
        if (ok) {
            emit fontLoaded(family, static_cast<qulonglong>(sourceNodeId));
        }
        return ok;
    }

    if (isLoaded(family)) {
        return true;
    }

    if (family.contains(QLatin1StringView("Mono"), Qt::CaseInsensitive)
        || family.contains(QLatin1StringView("Code"), Qt::CaseInsensitive)) {
        const bool ok = registerFamilyAlias(family, QFontDatabase::systemFont(QFontDatabase::FixedFont).family(), weight, style);
        if (ok) emit fontLoaded(family, static_cast<qulonglong>(sourceNodeId));
        return ok;
    }
    if (family.contains(QLatin1StringView("Serif"), Qt::CaseInsensitive)
        || family.contains(QLatin1StringView("Editorial"), Qt::CaseInsensitive)) {
        const bool ok = registerFamilyAlias(family, QStringLiteral("Georgia"), weight, style);
        if (ok) emit fontLoaded(family, static_cast<qulonglong>(sourceNodeId));
        return ok;
    }

    const bool ok = registerFamilyAlias(family, QFontDatabase::systemFont(QFontDatabase::GeneralFont).family(), weight, style);
    if (ok) emit fontLoaded(family, static_cast<qulonglong>(sourceNodeId));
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
