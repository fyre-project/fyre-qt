#include "fyre/qt/fyre_image_loader.h"

#include "fyre/qt/fyre_image_provider.h"
#include "fyre/qt/fyre_qt_types.h"

#include <fyre/bridge/url_sanitizer.hpp>

#include <QBuffer>
#include <QImageReader>
#include <QMutexLocker>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPointer>
#include <QUrl>

#include <algorithm>

namespace fyre::qt {

namespace {

bool isSafeProceduralImageUrl(const QString& trimmed) {
    return trimmed.startsWith(QLatin1StringView("image://fyre/"), Qt::CaseInsensitive)
        && !trimmed.contains(QLatin1StringView(".."))
        && !trimmed.contains(QLatin1Char('\\'))
        && !trimmed.contains(QLatin1Char('\0'));
}

bool isSafeBundledResourceImageUrl(const QString& trimmed) {
    return (trimmed.startsWith(QLatin1StringView("qrc:/"), Qt::CaseInsensitive)
            || trimmed.startsWith(QLatin1StringView(":/")))
        && !trimmed.contains(QLatin1StringView(".."))
        && !trimmed.contains(QLatin1Char('\\'))
        && !trimmed.contains(QLatin1Char('\0'));
}

} // namespace

QString toWireString(AsyncImagePhase phase) {
    switch (phase) {
    case AsyncImagePhase::Empty:
        return QStringLiteral("empty");
    case AsyncImagePhase::Loading:
        return QStringLiteral("loading");
    case AsyncImagePhase::Success:
        return QStringLiteral("success");
    case AsyncImagePhase::Failure:
        return QStringLiteral("failure");
    }
    return QStringLiteral("empty");
}

void FyreImageLoader::CacheState::evictToBudgetLocked(std::size_t limitEntries, std::size_t limitBytes) {
    while (!lru.empty() && (lru.size() > limitEntries || currentBytes > limitBytes)) {
        const auto& oldest = lru.back();
        currentBytes = (currentBytes >= oldest.second.bytes) ? (currentBytes - oldest.second.bytes) : 0;
        index.erase(oldest.first);
        lru.pop_back();
    }
}

void FyreImageLoader::CacheState::insertLocked(const std::string& key, QImage img) {
    const std::size_t byteSize = static_cast<std::size_t>(std::max<qsizetype>(0, img.sizeInBytes()));
    if (const auto it = index.find(key); it != index.end()) {
        currentBytes = (currentBytes >= it->second->second.bytes)
            ? (currentBytes - it->second->second.bytes)
            : 0;
        it->second->second = CacheItem{std::move(img), byteSize};
        currentBytes += byteSize;
        lru.splice(lru.begin(), lru, it->second);
    } else {
        lru.emplace_front(key, CacheItem{std::move(img), byteSize});
        index.emplace(key, lru.begin());
        currentBytes += byteSize;
    }
    evictToBudgetLocked(maxEntries, maxBytes);
}

QImage FyreImageLoader::CacheState::lookup(const QString& url) const {
    QMutexLocker locker(&mutex);
    const auto it = index.find(url.trimmed().toStdString());
    if (it == index.end()) {
        return {};
    }
    lru.splice(lru.begin(), lru, it->second);
    return it->second->second.image;
}

FyreImageLoader::FyreImageLoader(
    std::size_t maxEntries,
    std::size_t maxBytes,
    QObject* parent)
    : QObject(parent)
    , m_state(std::make_shared<CacheState>()) {
    m_state->maxEntries = std::max<std::size_t>(1, maxEntries);
    m_state->maxBytes = std::max<std::size_t>(4096, maxBytes);
}

FyreImageLoader& FyreImageLoader::shared() {
    static FyreImageLoader instance;
    return instance;
}

bool FyreImageLoader::isAllowedImageUrl(const QString& url) {
    const QString trimmed = url.trimmed();
    if (trimmed.isEmpty()) {
        return false;
    }
    if (isSafeProceduralImageUrl(trimmed) || isSafeBundledResourceImageUrl(trimmed)) {
        return true;
    }
    return fyre::bridge::sanitizeUrl(toStdString(trimmed), fyre::bridge::UrlContext::Image).has_value();
}

QImage FyreImageLoader::decodeImageSafely(const QByteArray& bytes, QString* errorOut) {
    if (bytes.isEmpty()) {
        if (errorOut) *errorOut = QStringLiteral("Empty image payload");
        return {};
    }
    if (static_cast<qint64>(bytes.size()) > kMaxDownloadBytes) {
        if (errorOut) *errorOut = QStringLiteral("Image payload exceeds 16 MiB size cap");
        return {};
    }

    QBuffer buffer;
    buffer.setData(bytes);
    if (!buffer.open(QIODevice::ReadOnly)) {
        if (errorOut) *errorOut = QStringLiteral("Failed to open image decode buffer");
        return {};
    }

    QImageReader reader(&buffer);
    reader.setAutoTransform(true);

    // Reject untrusted SVG/SVGZ image decoding
    const QByteArray fmt = reader.format().toLower();
    if (fmt == "svg" || fmt == "svgz") {
        if (errorOut) *errorOut = QStringLiteral("Blocked untrusted SVG image payload");
        return {};
    }

    // Pre-decode header dimension & pixel-bomb guard (<= 4096x4096, <= 16,777,216 pixels)
    const QSize headerSize = reader.size();
    if (headerSize.isValid()) {
        if (headerSize.width() <= 0 || headerSize.height() <= 0
            || headerSize.width() > kMaxImageDimension
            || headerSize.height() > kMaxImageDimension
            || static_cast<qint64>(headerSize.width()) * static_cast<qint64>(headerSize.height()) > kMaxImagePixels) {
            if (errorOut) {
                *errorOut = QStringLiteral("Blocked oversized image (%1x%2 exceeds %3x%3 limit)")
                    .arg(headerSize.width())
                    .arg(headerSize.height())
                    .arg(kMaxImageDimension);
            }
            return {};
        }
    }

    QImage img = reader.read();
    if (img.isNull()) {
        if (errorOut) {
            *errorOut = reader.errorString().isEmpty()
                ? QStringLiteral("Failed to decode image bytes")
                : reader.errorString();
        }
        return {};
    }

    if (img.width() > kMaxImageDimension || img.height() > kMaxImageDimension
        || static_cast<qint64>(img.width()) * static_cast<qint64>(img.height()) > kMaxImagePixels) {
        if (errorOut) {
            *errorOut = QStringLiteral("Blocked oversized decoded image (%1x%2 exceeds %3x%3 limit)")
                .arg(img.width())
                .arg(img.height())
                .arg(kMaxImageDimension);
        }
        return {};
    }

    return img;
}

void FyreImageLoader::setRemoteFetcher(RemoteFetcher fetcher) {
    QMutexLocker locker(&m_state->mutex);
    m_customFetcher = std::move(fetcher);
}

void FyreImageLoader::setLimits(std::size_t maxEntries, std::size_t maxBytes) {
    QMutexLocker locker(&m_state->mutex);
    m_state->maxEntries = std::max<std::size_t>(1, maxEntries);
    m_state->maxBytes = std::max<std::size_t>(4096, maxBytes);
    m_state->evictToBudgetLocked(m_state->maxEntries, m_state->maxBytes);
}

void FyreImageLoader::requestLoad(const QString& url) {
    const QString trimmed = url.trimmed();
    if (trimmed.isEmpty()) {
        return;
    }

    if (!isAllowedImageUrl(trimmed)) {
        {
            QMutexLocker locker(&m_state->mutex);
            m_state->phases.insert(trimmed, AsyncImagePhase::Failure);
            m_state->errors.insert(trimmed, QStringLiteral("Blocked unsafe image URL"));
        }
        emit imagePhaseChanged(trimmed, QStringLiteral("failure"));
        return;
    }

    const std::string key = trimmed.toStdString();

    {
        QMutexLocker locker(&m_state->mutex);
        if (const auto it = m_state->index.find(key); it != m_state->index.end()) {
            ++m_state->hits;
            m_state->lru.splice(m_state->lru.begin(), m_state->lru, it->second);
            m_state->phases.insert(trimmed, AsyncImagePhase::Success);
            m_state->errors.remove(trimmed);
            return;
        }
        if (m_state->phases.value(trimmed, AsyncImagePhase::Empty) == AsyncImagePhase::Loading) {
            return;
        }
        ++m_state->misses;
    }

    // Handle local procedural image://fyre/* synchronously
    if (isSafeProceduralImageUrl(trimmed)) {
        const QString name = trimmed.mid(13);
        QImage img = FyreProceduralImageProvider::generateProceduralImage(name);
        if (!img.isNull()) {
            {
                QMutexLocker locker(&m_state->mutex);
                m_state->insertLocked(key, std::move(img));
                m_state->phases.insert(trimmed, AsyncImagePhase::Success);
                m_state->errors.remove(trimmed);
            }
            emit imagePhaseChanged(trimmed, QStringLiteral("success"));
        } else {
            {
                QMutexLocker locker(&m_state->mutex);
                m_state->phases.insert(trimmed, AsyncImagePhase::Failure);
                m_state->errors.insert(trimmed, QStringLiteral("Procedural image not found"));
            }
            emit imagePhaseChanged(trimmed, QStringLiteral("failure"));
        }
        return;
    }

    // Handle sanitized data:image/(png|jpeg|webp|gif);base64,... synchronously with pre-decode bounds
    if (trimmed.startsWith(QLatin1StringView("data:"), Qt::CaseInsensitive)) {
        const qsizetype idx = trimmed.indexOf(QLatin1StringView(";base64,"), 0, Qt::CaseInsensitive);
        QImage img;
        QString err;
        if (idx > 0) {
            const QByteArray b64 = trimmed.mid(idx + 8).toLatin1();
            if (static_cast<qint64>(b64.size()) > (kMaxDownloadBytes / 3) * 4 + 16) {
                err = QStringLiteral("Data URI image exceeds 16 MiB size limit");
            } else {
                img = decodeImageSafely(QByteArray::fromBase64(b64), &err);
            }
        } else {
            err = QStringLiteral("Invalid data URI image");
        }
        if (!img.isNull()) {
            {
                QMutexLocker locker(&m_state->mutex);
                m_state->insertLocked(key, std::move(img));
                m_state->phases.insert(trimmed, AsyncImagePhase::Success);
                m_state->errors.remove(trimmed);
            }
            emit imagePhaseChanged(trimmed, QStringLiteral("success"));
        } else {
            {
                QMutexLocker locker(&m_state->mutex);
                m_state->phases.insert(trimmed, AsyncImagePhase::Failure);
                m_state->errors.insert(trimmed, err.isEmpty() ? QStringLiteral("Invalid data URI image") : err);
            }
            emit imagePhaseChanged(trimmed, QStringLiteral("failure"));
        }
        return;
    }

    // Handle bundled Qt resource paths (qrc:/ or :/) with pre-decode bounds
    if (isSafeBundledResourceImageUrl(trimmed)) {
        QString localPath = trimmed;
        if (localPath.startsWith(QLatin1StringView("qrc:/"), Qt::CaseInsensitive)) {
            localPath = localPath.mid(3);
        }
        QImageReader reader(localPath);
        const QSize headerSz = reader.size();
        QImage img;
        QString err;
        if (headerSz.isValid() && (headerSz.width() > kMaxImageDimension || headerSz.height() > kMaxImageDimension)) {
            err = QStringLiteral("Bundled resource image exceeds dimension cap");
        } else {
            img = reader.read();
            if (img.isNull()) {
                err = QStringLiteral("Resource image could not be loaded");
            }
        }
        if (!img.isNull()) {
            {
                QMutexLocker locker(&m_state->mutex);
                m_state->insertLocked(key, std::move(img));
                m_state->phases.insert(trimmed, AsyncImagePhase::Success);
                m_state->errors.remove(trimmed);
            }
            emit imagePhaseChanged(trimmed, QStringLiteral("success"));
        } else {
            {
                QMutexLocker locker(&m_state->mutex);
                m_state->phases.insert(trimmed, AsyncImagePhase::Failure);
                m_state->errors.insert(trimmed, err);
            }
            emit imagePhaseChanged(trimmed, QStringLiteral("failure"));
        }
        return;
    }

    // Remote HTTP / HTTPS fetch
    const QUrl parsed(trimmed);
    const QString scheme = parsed.scheme().toLower();
    if (!parsed.isValid() || (scheme != QLatin1StringView("http") && scheme != QLatin1StringView("https"))) {
        {
            QMutexLocker locker(&m_state->mutex);
            m_state->phases.insert(trimmed, AsyncImagePhase::Failure);
            m_state->errors.insert(trimmed, QStringLiteral("Unsupported or unsafe image URL scheme"));
        }
        emit imagePhaseChanged(trimmed, QStringLiteral("failure"));
        return;
    }

    RemoteFetcher customFetcher;
    {
        QMutexLocker locker(&m_state->mutex);
        m_state->phases.insert(trimmed, AsyncImagePhase::Loading);
        customFetcher = m_customFetcher;
    }
    emit imagePhaseChanged(trimmed, QStringLiteral("loading"));

    QPointer<FyreImageLoader> self(this);
    std::weak_ptr<CacheState> weakState = m_state;

    auto onDone = [self, weakState, trimmed, key](const QByteArray& bytes, const QString& err) {
        auto state = weakState.lock();
        if (!self || !state) {
            return;
        }
        if (!err.isEmpty() || bytes.isEmpty()) {
            {
                QMutexLocker locker(&state->mutex);
                state->phases.insert(trimmed, AsyncImagePhase::Failure);
                state->errors.insert(trimmed, err.isEmpty() ? QStringLiteral("Empty image response") : err);
            }
            emit self->imagePhaseChanged(trimmed, QStringLiteral("failure"));
            return;
        }
        QString decodeErr;
        QImage img = decodeImageSafely(bytes, &decodeErr);
        if (img.isNull()) {
            {
                QMutexLocker locker(&state->mutex);
                state->phases.insert(trimmed, AsyncImagePhase::Failure);
                state->errors.insert(trimmed, decodeErr.isEmpty() ? QStringLiteral("Failed to decode image bytes") : decodeErr);
            }
            emit self->imagePhaseChanged(trimmed, QStringLiteral("failure"));
            return;
        }
        {
            QMutexLocker locker(&state->mutex);
            state->insertLocked(key, std::move(img));
            state->phases.insert(trimmed, AsyncImagePhase::Success);
            state->errors.remove(trimmed);
        }
        emit self->imagePhaseChanged(trimmed, QStringLiteral("success"));
    };

    if (customFetcher) {
        customFetcher(trimmed, std::move(onDone));
        return;
    }

    if (m_nam == nullptr) {
        m_nam = new QNetworkAccessManager(this);
    }
    QNetworkRequest req(parsed);
    req.setTransferTimeout(kTransferTimeoutMs);
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    QNetworkReply* reply = m_nam->get(req);
    auto oversized = std::make_shared<bool>(false);
    connect(reply, &QNetworkReply::downloadProgress, this, [reply, oversized](qint64 received, qint64 total) {
        if (received > kMaxDownloadBytes || (total > 0 && total > kMaxDownloadBytes)) {
            *oversized = true;
            reply->abort();
        }
    });
    connect(reply, &QNetworkReply::finished, this, [reply, oversized, onDone = std::move(onDone)]() mutable {
        reply->deleteLater();
        if (*oversized) {
            onDone({}, QStringLiteral("Remote image exceeds 16 MiB size cap"));
            return;
        }
        if (reply->error() != QNetworkReply::NoError) {
            onDone({}, reply->errorString());
            return;
        }
        onDone(reply->read(kMaxDownloadBytes + 1), {});
    });
}

QString FyreImageLoader::phaseForUrl(const QString& url) const {
    QMutexLocker locker(&m_state->mutex);
    return toWireString(m_state->phases.value(url.trimmed(), AsyncImagePhase::Empty));
}

QString FyreImageLoader::errorForUrl(const QString& url) const {
    QMutexLocker locker(&m_state->mutex);
    return m_state->errors.value(url.trimmed());
}

QString FyreImageLoader::resolvedImageSource(const QString& url) const {
    const QString trimmed = url.trimmed();
    if (trimmed.isEmpty() || !isAllowedImageUrl(trimmed)) {
        return {};
    }
    if (isSafeProceduralImageUrl(trimmed)) {
        return trimmed;
    }
    return QStringLiteral("image://fyre-async/") + QString::fromUtf8(QUrl::toPercentEncoding(trimmed));
}

QImage FyreImageLoader::cachedImage(const QString& url) const {
    return m_state->lookup(url);
}

std::size_t FyreImageLoader::entryCount() const {
    QMutexLocker locker(&m_state->mutex);
    return m_state->lru.size();
}

std::size_t FyreImageLoader::totalCachedBytes() const {
    QMutexLocker locker(&m_state->mutex);
    return m_state->currentBytes;
}

quint64 FyreImageLoader::cacheHits() const {
    QMutexLocker locker(&m_state->mutex);
    return m_state->hits;
}

quint64 FyreImageLoader::cacheMisses() const {
    QMutexLocker locker(&m_state->mutex);
    return m_state->misses;
}

void FyreImageLoader::shrinkIfNeeded(bool aggressive) {
    QMutexLocker locker(&m_state->mutex);
    if (aggressive) {
        m_state->lru.clear();
        m_state->index.clear();
        m_state->currentBytes = 0;
        return;
    }
    m_state->evictToBudgetLocked(
        std::max<std::size_t>(1, m_state->maxEntries / 2),
        m_state->maxBytes / 2);
}

void FyreImageLoader::clear() {
    QMutexLocker locker(&m_state->mutex);
    m_state->lru.clear();
    m_state->index.clear();
    m_state->phases.clear();
    m_state->errors.clear();
    m_state->currentBytes = 0;
    m_state->hits = 0;
    m_state->misses = 0;
}

FyreAsyncImageProvider::FyreAsyncImageProvider(FyreImageLoader* loader)
    : QQuickImageProvider(QQuickImageProvider::Image)
    , m_cacheState(loader != nullptr ? loader->weakCacheState() : FyreImageLoader::shared().weakCacheState())
    , m_useSharedFallback(loader == nullptr) {}

QImage FyreAsyncImageProvider::requestImage(
    const QString& id,
    QSize* size,
    const QSize& requestedSize) {
    auto state = m_cacheState.lock();
    if (!state && m_useSharedFallback) {
        state = FyreImageLoader::shared().weakCacheState().lock();
    }
    if (!state) {
        if (size != nullptr) {
            *size = QSize();
        }
        return {};
    }

    const QString decodedUrl = QUrl::fromPercentEncoding(id.toUtf8());
    QImage img = state->lookup(decodedUrl);
    if (!img.isNull() && requestedSize.isValid() && requestedSize.width() > 0 && requestedSize.height() > 0) {
        img = img.scaled(requestedSize, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    }
    if (size != nullptr) {
        *size = img.isNull() ? QSize() : img.size();
    }
    return img;
}

} // namespace fyre::qt
