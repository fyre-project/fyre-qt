#include "fyre/qt/fyre_image_loader.h"

#include "fyre/qt/fyre_image_provider.h"

#include <QMutexLocker>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPointer>
#include <QUrl>

#include <algorithm>

namespace fyre::qt {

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
    if (trimmed.startsWith(QLatin1StringView("image://fyre/"), Qt::CaseInsensitive)) {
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

    // Handle data:image/*;base64,... synchronously with size cap
    if (trimmed.startsWith(QLatin1StringView("data:"), Qt::CaseInsensitive)) {
        const qsizetype idx = trimmed.indexOf(QLatin1StringView(";base64,"), 0, Qt::CaseInsensitive);
        QImage img;
        bool tooLarge = false;
        if (idx > 0) {
            const QByteArray b64 = trimmed.mid(idx + 8).toLatin1();
            if (static_cast<qint64>(b64.size()) > (kMaxDownloadBytes / 3) * 4 + 16) {
                tooLarge = true;
            } else {
                const QByteArray raw = QByteArray::fromBase64(b64);
                if (static_cast<qint64>(raw.size()) <= kMaxDownloadBytes) {
                    img.loadFromData(raw);
                } else {
                    tooLarge = true;
                }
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
                m_state->errors.insert(
                    trimmed,
                    tooLarge ? QStringLiteral("Data URI image exceeds size limit")
                             : QStringLiteral("Invalid data URI image"));
            }
            emit imagePhaseChanged(trimmed, QStringLiteral("failure"));
        }
        return;
    }

    // Explicitly block file:// URLs for security parity with FyreStore and LocalVssParser
    if (trimmed.startsWith(QLatin1StringView("file://"), Qt::CaseInsensitive)) {
        {
            QMutexLocker locker(&m_state->mutex);
            m_state->phases.insert(trimmed, AsyncImagePhase::Failure);
            m_state->errors.insert(trimmed, QStringLiteral("Blocked unsafe file:// image URL"));
        }
        emit imagePhaseChanged(trimmed, QStringLiteral("failure"));
        return;
    }

    // Handle bundled Qt resource paths (qrc:/ or :/)
    if (trimmed.startsWith(QLatin1StringView("qrc:/")) || trimmed.startsWith(QLatin1StringView(":/"))) {
        QString localPath = trimmed;
        if (localPath.startsWith(QLatin1StringView("qrc:/"))) {
            localPath = localPath.mid(3);
        }
        QImage img(localPath);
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
                m_state->errors.insert(trimmed, QStringLiteral("Resource image could not be loaded"));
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
        if (static_cast<qint64>(bytes.size()) > kMaxDownloadBytes) {
            {
                QMutexLocker locker(&state->mutex);
                state->phases.insert(trimmed, AsyncImagePhase::Failure);
                state->errors.insert(trimmed, QStringLiteral("Remote image exceeds 16 MiB size cap"));
            }
            emit self->imagePhaseChanged(trimmed, QStringLiteral("failure"));
            return;
        }
        QImage img;
        if (!img.loadFromData(bytes) || img.isNull()) {
            {
                QMutexLocker locker(&state->mutex);
                state->phases.insert(trimmed, AsyncImagePhase::Failure);
                state->errors.insert(trimmed, QStringLiteral("Failed to decode image bytes"));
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
    if (trimmed.isEmpty()) {
        return {};
    }
    if (trimmed.startsWith(QLatin1StringView("image://fyre/"), Qt::CaseInsensitive)) {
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
