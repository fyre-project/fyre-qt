#pragma once

#include <QByteArray>
#include <QImage>
#include <QMutex>
#include <QObject>
#include <QQuickImageProvider>
#include <QString>
#include <QVariantMap>

#include <cstddef>
#include <functional>
#include <list>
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

    using RemoteFetcher = std::function<void(
        const QString& url,
        std::function<void(const QByteArray& bytes, const QString& error)> completion)>;

    explicit FyreImageLoader(
        std::size_t maxEntries = kDefaultMaxEntries,
        std::size_t maxBytes = kDefaultMaxBytes,
        QObject* parent = nullptr);
    ~FyreImageLoader() override = default;

    static FyreImageLoader& shared();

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

signals:
    void imagePhaseChanged(const QString& url, const QString& phase);

private:
    struct CacheItem {
        QImage image;
        std::size_t bytes = 0;
    };

    void insertIntoLruLocked(const std::string& key, QImage img);
    void evictToBudgetLocked(std::size_t maxEntries, std::size_t maxBytes);

    mutable QMutex m_mutex;
    std::size_t m_maxEntries = kDefaultMaxEntries;
    std::size_t m_maxBytes = kDefaultMaxBytes;
    std::size_t m_currentBytes = 0;
    quint64 m_hits = 0;
    quint64 m_misses = 0;

    using LruList = std::list<std::pair<std::string, CacheItem>>;
    mutable LruList m_lru;
    mutable std::unordered_map<std::string, LruList::iterator> m_index;
    QHash<QString, AsyncImagePhase> m_phases;
    QHash<QString, QString> m_errors;

    RemoteFetcher m_customFetcher;
    QNetworkAccessManager* m_nam = nullptr;
};

class FyreAsyncImageProvider : public QQuickImageProvider {
public:
    explicit FyreAsyncImageProvider(FyreImageLoader* loader = nullptr);

    QImage requestImage(const QString& id, QSize* size, const QSize& requestedSize) override;

private:
    FyreImageLoader* m_loader = nullptr;
};

} // namespace fyre::qt
