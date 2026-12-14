#pragma once

#include "fyre/qt/fyre_qt_types.h"

#include <QByteArray>
#include <QHash>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QStringList>
#include <QUrl>
#include <QVector>

#include <functional>
#include <optional>

namespace fyre::qt {

class FyreEngine;

struct FyreWindowRecord {
    quint64 windowId = 0;
    fyre::bridge::TabId tabId = fyre::bridge::kInvalidTabId;
    QString url;
    QString title;
    int width = 1024;
    int height = 720;
};

class FyreWindowCoordinator : public QObject {
    Q_OBJECT

public:
    using WindowFactory = std::function<bool(const FyreWindowRecord&)>;

    explicit FyreWindowCoordinator(FyreEngine* engine, QObject* parent = nullptr);
    ~FyreWindowCoordinator() override = default;

    void setWindowFactory(WindowFactory factory);

    [[nodiscard]] static bool isUrlSchemeAllowed(const QString& rawUrl);

    quint64 openWindow(
        const QString& url,
        const QString& title = {},
        int width = 1024,
        int height = 720);
    bool closeWindow(quint64 windowId);
    [[nodiscard]] QVector<quint64> windowIds() const;
    [[nodiscard]] std::optional<FyreWindowRecord> windowRecord(quint64 windowId) const;

signals:
    void windowOpened(const QString& windowId, const QString& url);
    void windowClosed(const QString& windowId);
    void windowRejected(const QString& url, const QString& reason);

private:
    QPointer<FyreEngine> m_engine;
    WindowFactory m_factory;
    quint64 m_nextWindowId = 1;
    QHash<quint64, FyreWindowRecord> m_windows;
};

class FyreDeepLinkRouter : public QObject {
    Q_OBJECT

public:
    explicit FyreDeepLinkRouter(FyreEngine* engine, QObject* parent = nullptr);
    ~FyreDeepLinkRouter() override;

    void registerScheme(const QString& scheme);
    void unregisterScheme(const QString& scheme);
    [[nodiscard]] QStringList registeredSchemes() const { return m_schemes; }

    [[nodiscard]] static bool isSafeDeepLink(const QUrl& url, const QStringList& allowedSchemes);
    [[nodiscard]] static QString mapDeepLinkToPath(const QUrl& url);

public slots:
    bool handleDeepLink(const QUrl& url);

signals:
    void deepLinkRouted(const QUrl& url, const QString& targetPath);
    void deepLinkRejected(const QUrl& url, const QString& reason);

private:
    QPointer<FyreEngine> m_engine;
    QStringList m_schemes;
};

struct FyreRestorableTabState {
    QString currentUrl;
    QStringList history;
    int historyIndex = 0;

    [[nodiscard]] bool operator==(const FyreRestorableTabState& other) const = default;
};

struct FyreRestorableSessionState {
    static constexpr int kSchemaVersion = 1;
    static constexpr qsizetype kMaxJsonBytes = 64 * 1024;

    int schemaVersion = kSchemaVersion;
    QString themeId = QStringLiteral("tokyo-night");
    int activeTabIndex = 0;
    QVector<FyreRestorableTabState> tabs;
    QVariantMap metadata;

    [[nodiscard]] std::optional<QByteArray> toJson() const;
    [[nodiscard]] static std::optional<FyreRestorableSessionState> fromJson(const QByteArray& json);

    [[nodiscard]] bool operator==(const FyreRestorableSessionState& other) const = default;
};

} // namespace fyre::qt
