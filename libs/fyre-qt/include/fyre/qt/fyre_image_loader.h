#pragma once

#include <QByteArray>
#include <QHash>
#include <QImage>
#include <QMutex>
#include <QObject>
#include <QQuickImageProvider>
#include <QString>
#include <QVariantMap>

#include <cstddef>
#include <functional>
#include <list>
#include <memory>
#include <string>
#include <unordered_map>

class QNetworkAccessManager;

namespace fyre::qt {

enum class AsyncImagePhase {
    Empty,
    Loading,
    Success,
    Failure,
};

[[nodiscard]] QString toWireString(AsyncImagePhase phase);

class FyreImageLoader : public QObject {
    Q_OBJECT

public:
    static constexpr std::size_t kDefaultMaxEntries = 64;
    static constexpr std::size_t kDefaultMaxBytes = 32u * 1024u * 1024u;
    static constexpr qint64 kMaxDownloadBytes = 16 * 1024 * 1024;
    static constexpr int kMaxImageDimension = 4096;
    static constexpr qint64 kMaxImagePixels = 4096LL * 4096LL;
    static constexpr int kTransferTimeoutMs = 15000;

    struct CacheItem {
        QImage image;
        std::size_t bytes = 0;
    };

    struct CacheState {
        mutable QMutex mutex;
        std::size_t maxEntries = kDefaultMaxEntries;
        std::size_t maxBytes = kDefaultMaxBytes;
        std::size_t currentBytes = 0;
        quint64 hits = 0;
        quint64 misses = 0;

        using LruList = std::list<std::pair<std::string, CacheItem>>;
        mutable LruList lru;
        mutable std::unordered_map<std::string, LruList::iterator> index;
        QHash<QString, AsyncImagePhase> phases;
        QHash<QString, QString> errors;

        void insertLocked(const std::string& key, QImage img);
        void evictToBudgetLocked(std::size_t limitEntries, std::size_t limitBytes);
        [[nodiscard]] QImage lookup(const QString& url) const;
    };

    using RemoteFetcher = std::function<void(
        const QString& url,
        std::function<void(const QByteArray& bytes, const QString& error)> completion)>;

    explicit FyreImageLoader(
        std::size_t maxEntries = kDefaultMaxEntries,
        std::size_t maxBytes = kDefaultMaxBytes,
        QObject* parent = nullptr);
    ~FyreImageLoader() override = default;

    static FyreImageLoader& shared();

    [[nodiscard]] static bool isAllowedImageUrl(const QString& url);
    [[nodiscard]] static QImage decodeImageSafely(const QByteArray& bytes, QString* errorOut = nullptr);

    void setRemoteFetcher(RemoteFetcher fetcher);
    void setLimits(std::size_t maxEntries, std::size_t maxBytes);

    Q_INVOKABLE void requestLoad(const QString& url);
    Q_INVOKABLE QString phaseForUrl(const QString& url) const;
    Q_INVOKABLE QString errorForUrl(const QString& url) const;
    Q_INVOKABLE QString resolvedImageSource(const QString& url) const;

    [[nodiscard]] QImage cachedImage(const QString& url) const;
    [[nodiscard]] std::size_t entryCount() const;
    [[nodiscard]] std::size_t totalCachedBytes() const;
    [[nodiscard]] quint64 cacheHits() const;
    [[nodiscard]] quint64 cacheMisses() const;

    void shrinkIfNeeded(bool aggressive = false);
    void clear();

    [[nodiscard]] std::weak_ptr<CacheState> weakCacheState() const { return m_state; }

signals:
    void imagePhaseChanged(const QString& url, const QString& phase);

private:
    std::shared_ptr<CacheState> m_state;
    RemoteFetcher m_customFetcher;
    QNetworkAccessManager* m_nam = nullptr;
};

class FyreAsyncImageProvider : public QQuickImageProvider {
public:
    explicit FyreAsyncImageProvider(FyreImageLoader* loader = nullptr);

    QImage requestImage(const QString& id, QSize* size, const QSize& requestedSize) override;

private:
    std::weak_ptr<FyreImageLoader::CacheState> m_cacheState;
    bool m_useSharedFallback = false;
};

} // namespace fyre::qt
