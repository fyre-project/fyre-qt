#pragma once

#include "fyre/qt/fyre_qt_types.h"

#include <QByteArray>
#include <QHash>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QVector>

#include <functional>
#include <memory>
#include <optional>

class QNetworkAccessManager;

namespace fyre::qt {

struct RegisteredFontFace {
    QString familyAlias;
    QString actualFamily;
    int weight = 400;
    QString style = QStringLiteral("normal"); // "normal" | "italic" | "oblique"
    QString sourceUrl;
    int applicationFontId = -1;
};

class FyreFontRegistry : public QObject {
    Q_OBJECT

public:
    static constexpr qint64 kMaxFontBytes = 16 * 1024 * 1024;
    static constexpr int kTransferTimeoutMs = 15000;

    using RemoteFetcher = std::function<void(
        const QString& url,
        std::function<void(const QByteArray& bytes, const QString& error)> completion)>;

    explicit FyreFontRegistry(QObject* parent = nullptr);
    ~FyreFontRegistry() override;

    FyreFontRegistry(const FyreFontRegistry&) = delete;
    FyreFontRegistry& operator=(const FyreFontRegistry&) = delete;

    void setDiskCacheDirectory(const QString& dirPath);
    [[nodiscard]] QString diskCacheDirectory() const;
    void setRemoteFetcher(RemoteFetcher fetcher);

    [[nodiscard]] static bool isUnsupportedWoffPayload(const QByteArray& fontBytes);
    [[nodiscard]] static bool isAllowedFontSourceUrl(const QString& url);

    bool registerFontBytes(
        const QString& familyAlias,
        const QByteArray& fontBytes,
        int weight = 400,
        const QString& style = QStringLiteral("normal"),
        const QString& sourceUrl = {},
        fyre::bridge::NodeId sourceNodeId = fyre::bridge::kInvalidNodeId);
    bool registerFontFile(
        const QString& familyAlias,
        const QString& filePath,
        int weight = 400,
        const QString& style = QStringLiteral("normal"));
    bool registerFamilyAlias(
        const QString& familyAlias,
        const QString& targetSystemFamily,
        int weight = 400,
        const QString& style = QStringLiteral("normal"));

    // Register directly from crane-mock v0.3.0 CRANE_EVENT_FONT_FACE binary payload
    bool registerFromPayload(const fyre::bridge::FontFacePayload& payload);

    // Register from <FontFace> VML element attributes
    bool registerFromAttributes(
        const QString& family,
        const QString& src,
        const QString& weight = QStringLiteral("400"),
        const QString& style = QStringLiteral("normal"),
        fyre::bridge::NodeId sourceNodeId = fyre::bridge::kInvalidNodeId);

    [[nodiscard]] bool isLoaded(const QString& family) const;
    [[nodiscard]] QString resolveFamily(
        const QString& requestedFamily,
        int requestedWeight = 400,
        const QString& requestedStyle = QStringLiteral("normal")) const;
    [[nodiscard]] std::optional<RegisteredFontFace> matchFontFace(
        const QString& requestedFamily,
        int requestedWeight = 400,
        const QString& requestedStyle = QStringLiteral("normal")) const;
    [[nodiscard]] QStringList loadedFamilies() const;
    [[nodiscard]] int loadedCount() const;
    [[nodiscard]] QString cachedFilePathForUrl(const QString& url) const;

    void clearRemoteFonts();

signals:
    void fontLoaded(const QString& family, const QString& sourceNodeId);
    void fontLoadFailed(const QString& family, const QString& errorMessage, const QString& sourceNodeId);

private:
    static int parseWeightString(const QString& raw);
    static QString normalizeStyleString(const QString& raw);
    static QString styleToString(fyre::bridge::FontStyle style);
    void fetchRemoteFont(
        const QString& family,
        const QString& url,
        int weight,
        const QString& style,
        fyre::bridge::NodeId sourceNodeId);
    void writeFontToDiskCache(const QString& url, const QByteArray& bytes) const;
    QByteArray readFontFromDiskCache(const QString& url) const;

    QString m_cacheDir;
    RemoteFetcher m_customFetcher;
    QNetworkAccessManager* m_nam = nullptr;
    QHash<QString, QVector<RegisteredFontFace>> m_facesByAlias;
    QVector<int> m_applicationFontIds;
};

} // namespace fyre::qt
