#include "fyre/qt/fyre_image_loader.h"

#include "fyre/qt/fyre_image_provider.h"

#include <QMutexLocker>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QUrl>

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

FyreImageLoader::FyreImageLoader(
    std::size_t maxEntries,
    std::size_t maxBytes,
    QObject* parent)
    : QObject(parent)
    , m_maxEntries(std::max<std::size_t>(1, maxEntries))
    , m_maxBytes(std::max<std::size_t>(4096, maxBytes)) {}

FyreImageLoader& FyreImageLoader::shared() {
    static FyreImageLoader instance;
    return instance;
}

void FyreImageLoader::setRemoteFetcher(RemoteFetcher fetcher) {
    QMutexLocker locker(&m_mutex);
    m_customFetcher = std::move(fetcher);
}

void FyreImageLoader::setLimits(std::size_t maxEntries, std::size_t maxBytes) {
    QMutexLocker locker(&m_mutex);
    m_maxEntries = std::max<std::size_t>(1, maxEntries);
    m_maxBytes = std::max<std::size_t>(4096, maxBytes);
    evictToBudgetLocked(m_maxEntries, m_maxBytes);
}

void FyreImageLoader::evictToBudgetLocked(std::size_t maxEntries, std::size_t maxBytes) {
    while (!m_lru.empty() && (m_lru.size() > maxEntries || m_currentBytes > maxBytes)) {
        const auto& oldest = m_lru.back();
        m_currentBytes = (m_currentBytes >= oldest.second.bytes) ? (m_currentBytes - oldest.second.bytes) : 0;
        m_index.erase(oldest.first);
        m_lru.pop_back();
    }
}

void FyreImageLoader::insertIntoLruLocked(const std::string& key, QImage img) {
    const std::size_t byteSize = static_cast<std::size_t>(std::max<qsizetype>(0, img.sizeInBytes()));
    if (const auto it = m_index.find(key); it != m_index.end()) {
        m_currentBytes = (m_currentBytes >= it->second->second.bytes)
            ? (m_currentBytes - it->second->second.bytes)
            : 0;
        it->second->second = CacheItem{std::move(img), byteSize};
        m_currentBytes += byteSize;
        m_lru.splice(m_lru.begin(), m_lru, it->second);
    } else {
        m_lru.emplace_front(key, CacheItem{std::move(img), byteSize});
        m_index.emplace(key, m_lru.begin());
        m_currentBytes += byteSize;
    }
    evictToBudgetLocked(m_maxEntries, m_maxBytes);
}

void FyreImageLoader::requestLoad(const QString& url) {
    const QString trimmed = url.trimmed();
    if (trimmed.isEmpty()) {
        return;
    }
    const std::string key = trimmed.toStdString();

    {
        QMutexLocker locker(&m_mutex);
        if (const auto it = m_index.find(key); it != m_index.end()) {
            ++m_hits;
            m_lru.splice(m_lru.begin(), m_lru, it->second);
            m_phases.insert(trimmed, AsyncImagePhase::Success);
            m_errors.remove(trimmed);
            return;
        }
        if (m_phases.value(trimmed, AsyncImagePhase::Empty) == AsyncImagePhase::Loading) {
            return;
        }
        ++m_misses;
    }

    // Handle local procedural image://fyre/* synchronously
    if (trimmed.startsWith(QLatin1StringView("image://fyre/"), Qt::CaseInsensitive)) {
        const QString name = trimmed.mid(13);
        QImage img = FyreProceduralImageProvider::generateProceduralImage(name);
        if (!img.isNull()) {
            {
                QMutexLocker locker(&m_mutex);
                insertIntoLruLocked(key, std::move(img));
                m_phases.insert(trimmed, AsyncImagePhase::Success);
                m_errors.remove(trimmed);
            }
            emit imagePhaseChanged(trimmed, QStringLiteral("success"));
        } else {
            {
                QMutexLocker locker(&m_mutex);
                m_phases.insert(trimmed, AsyncImagePhase::Failure);
                m_errors.insert(trimmed, QStringLiteral("Procedural image not found"));
            }
            emit imagePhaseChanged(trimmed, QStringLiteral("failure"));
        }
        return;
    }

    // Handle data:image/*;base64,... synchronously
    if (trimmed.startsWith(QLatin1StringView("data:"), Qt::CaseInsensitive)) {
        const qsizetype idx = trimmed.indexOf(QLatin1StringView(";base64,"), 0, Qt::CaseInsensitive);
        QImage img;
        if (idx > 0) {
            img.loadFromData(QByteArray::fromBase64(trimmed.mid(idx + 8).toLatin1()));
        }
        if (!img.isNull()) {
            {
                QMutexLocker locker(&m_mutex);
                insertIntoLruLocked(key, std::move(img));
                m_phases.insert(trimmed, AsyncImagePhase::Success);
                m_errors.remove(trimmed);
            }
            emit imagePhaseChanged(trimmed, QStringLiteral("success"));
        } else {
            {
                QMutexLocker locker(&m_mutex);
                m_phases.insert(trimmed, AsyncImagePhase::Failure);
                m_errors.insert(trimmed, QStringLiteral("Invalid data URI image"));
            }
            emit imagePhaseChanged(trimmed, QStringLiteral("failure"));
        }
        return;
    }

    // Handle local qrc:/ or file paths
    if (trimmed.startsWith(QLatin1StringView("qrc:/")) || trimmed.startsWith(QLatin1StringView(":/"))
        || trimmed.startsWith(QLatin1StringView("file://"))) {
        QString localPath = trimmed;
        if (localPath.startsWith(QLatin1StringView("qrc:/"))) {
            localPath = localPath.mid(3);
        } else if (localPath.startsWith(QLatin1StringView("file://"))) {
            localPath = QUrl(localPath).toLocalFile();
        }
        QImage img(localPath);
        if (!img.isNull()) {
            {
                QMutexLocker locker(&m_mutex);
                insertIntoLruLocked(key, std::move(img));
                m_phases.insert(trimmed, AsyncImagePhase::Success);
                m_errors.remove(trimmed);
            }
            emit imagePhaseChanged(trimmed, QStringLiteral("success"));
        } else {
            {
                QMutexLocker locker(&m_mutex);
                m_phases.insert(trimmed, AsyncImagePhase::Failure);
                m_errors.insert(trimmed, QStringLiteral("Local image could not be loaded"));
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
            QMutexLocker locker(&m_mutex);
            m_phases.insert(trimmed, AsyncImagePhase::Failure);
            m_errors.insert(trimmed, QStringLiteral("Unsupported or unsafe image URL scheme"));
        }
        emit imagePhaseChanged(trimmed, QStringLiteral("failure"));
        return;
    }

    RemoteFetcher customFetcher;
    {
        QMutexLocker locker(&m_mutex);
        m_phases.insert(trimmed, AsyncImagePhase::Loading);
        customFetcher = m_customFetcher;
    }
    emit imagePhaseChanged(trimmed, QStringLiteral("loading"));

    auto onDone = [this, trimmed, key](const QByteArray& bytes, const QString& err) {
        if (!err.isEmpty() || bytes.isEmpty()) {
            {
                QMutexLocker locker(&m_mutex);
                m_phases.insert(trimmed, AsyncImagePhase::Failure);
                m_errors.insert(trimmed, err.isEmpty() ? QStringLiteral("Empty image response") : err);
            }
            emit imagePhaseChanged(trimmed, QStringLiteral("failure"));
            return;
        }
        QImage img;
        if (!img.loadFromData(bytes) || img.isNull()) {
            {
                QMutexLocker locker(&m_mutex);
                m_phases.insert(trimmed, AsyncImagePhase::Failure);
                m_errors.insert(trimmed, QStringLiteral("Failed to decode image bytes"));
            }
            emit imagePhaseChanged(trimmed, QStringLiteral("failure"));
            return;
        }
        {
            QMutexLocker locker(&m_mutex);
            insertIntoLruLocked(key, std::move(img));
            m_phases.insert(trimmed, AsyncImagePhase::Success);
            m_errors.remove(trimmed);
        }
        emit imagePhaseChanged(trimmed, QStringLiteral("success"));
    };

    if (customFetcher) {
        customFetcher(trimmed, std::move(onDone));
        return;
    }

    if (m_nam == nullptr) {
        m_nam = new QNetworkAccessManager(this);
    }
    QNetworkRequest req(parsed);
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    QNetworkReply* reply = m_nam->get(req);
    connect(reply, &QNetworkReply::finished, this, [reply, onDone = std::move(onDone)]() mutable {
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError) {
            onDone({}, reply->errorString());
            return;
        }
        onDone(reply->readAll(), {});
    });
}

QString FyreImageLoader::phaseForUrl(const QString& url) const {
    QMutexLocker locker(&m_mutex);
    return toWireString(m_phases.value(url.trimmed(), AsyncImagePhase::Empty));
}

QString FyreImageLoader::errorForUrl(const QString& url) const {
    QMutexLocker locker(&m_mutex);
    return m_errors.value(url.trimmed());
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
    QMutexLocker locker(&m_mutex);
    const auto it = m_index.find(url.trimmed().toStdString());
    if (it == m_index.end()) {
        return {};
    }
    m_lru.splice(m_lru.begin(), m_lru, it->second);
    return it->second->second.image;
}

std::size_t FyreImageLoader::entryCount() const {
    QMutexLocker locker(&m_mutex);
    return m_lru.size();
}

std::size_t FyreImageLoader::totalCachedBytes() const {
    QMutexLocker locker(&m_mutex);
    return m_currentBytes;
}

quint64 FyreImageLoader::cacheHits() const {
    QMutexLocker locker(&m_mutex);
    return m_hits;
}

quint64 FyreImageLoader::cacheMisses() const {
    QMutexLocker locker(&m_mutex);
    return m_misses;
}

void FyreImageLoader::shrinkIfNeeded(bool aggressive) {
    QMutexLocker locker(&m_mutex);
    if (aggressive) {
        m_lru.clear();
        m_index.clear();
        m_currentBytes = 0;
        return;
    }
    evictToBudgetLocked(std::max<std::size_t>(1, m_maxEntries / 2), m_maxBytes / 2);
}

void FyreImageLoader::clear() {
    QMutexLocker locker(&m_mutex);
    m_lru.clear();
    m_index.clear();
    m_phases.clear();
    m_errors.clear();
    m_currentBytes = 0;
    m_hits = 0;
    m_misses = 0;
}

FyreAsyncImageProvider::FyreAsyncImageProvider(FyreImageLoader* loader)
    : QQuickImageProvider(QQuickImageProvider::Image)
    , m_loader(loader) {}

QImage FyreAsyncImageProvider::requestImage(
    const QString& id,
    QSize* size,
    const QSize& requestedSize) {
    FyreImageLoader* loader = m_loader != nullptr ? m_loader : &FyreImageLoader::shared();
    const QString decodedUrl = QUrl::fromPercentEncoding(id.toUtf8());
    QImage img = loader->cachedImage(decodedUrl);
    if (!img.isNull() && requestedSize.isValid() && requestedSize.width() > 0 && requestedSize.height() > 0) {
        img = img.scaled(requestedSize, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    }
    if (size != nullptr) {
        *size = img.isNull() ? QSize() : img.size();
    }
    return img;
}

} // namespace fyre::qt
