#pragma once

#include "fyre/qt/fyre_qt_types.h"

#include <QObject>
#include <QString>
#include <QVariantList>
#include <QVariantMap>
#include <QVector>

#include <cstddef>
#include <list>
#include <string>
#include <unordered_map>

namespace fyre::qt {

[[nodiscard]] QString presentationHintToWireString(fyre::bridge::PresentationHint hint);

struct NavigationStackEntry {
    QString url;
    QString title;
    int entryIndex = 0;
    QString entryKey;
    fyre::bridge::PresentationHint presentationHint = fyre::bridge::PresentationHint::None;
    QVariantMap frozenSnapshot;

    [[nodiscard]] QVariantMap toVariantMap() const;
};

class FyreNavigationCoordinator : public QObject {
    Q_OBJECT

    Q_PROPERTY(int stackDepth READ stackDepth NOTIFY navigationChanged)
    Q_PROPERTY(QVariantList stackEntries READ stackEntriesVariant NOTIFY navigationChanged)
    Q_PROPERTY(QString lastTransitionHint READ lastTransitionHint NOTIFY navigationChanged)
    Q_PROPERTY(quint64 transitionVersion READ transitionVersion NOTIFY navigationChanged)
    Q_PROPERTY(QVariantMap activeSheet READ activeSheet NOTIFY presentationChanged)
    Q_PROPERTY(QVariantMap activeFullScreenCover READ activeFullScreenCover NOTIFY presentationChanged)
    Q_PROPERTY(QVariantMap errorBanner READ errorBanner NOTIFY errorBannerChanged)
    Q_PROPERTY(int frozenSnapshotCount READ frozenSnapshotCount NOTIFY navigationChanged)

public:
    static constexpr std::size_t kMaxFrozenSnapshots = 16;

    explicit FyreNavigationCoordinator(QObject* parent = nullptr);
    ~FyreNavigationCoordinator() override = default;

    [[nodiscard]] int stackDepth() const { return static_cast<int>(m_stack.size()); }
    [[nodiscard]] const QVector<NavigationStackEntry>& entries() const { return m_stack; }
    [[nodiscard]] QVariantList stackEntriesVariant() const;
    [[nodiscard]] QString lastTransitionHint() const { return presentationHintToWireString(m_lastHint); }
    [[nodiscard]] quint64 transitionVersion() const { return m_transitionVersion; }
    [[nodiscard]] QVariantMap activeSheet() const { return m_activeSheet; }
    [[nodiscard]] QVariantMap activeFullScreenCover() const { return m_activeFullScreenCover; }
    [[nodiscard]] QVariantMap errorBanner() const { return m_errorBanner; }
    [[nodiscard]] int frozenSnapshotCount() const { return static_cast<int>(m_frozenLru.size()); }

    void recordFrozenSnapshot(const QString& entryKey, const QVariantMap& snapshot);
    [[nodiscard]] QVariantMap frozenSnapshotForKey(const QString& entryKey) const;

    void applyNavigationEvent(
        const fyre::bridge::NavigationEvent& event,
        const QVariantMap& previousRootSnapshot = {},
        const QVariantMap& newRootSnapshot = {});

    void applyNavigationFailure(const fyre::bridge::NavigationFailure& failure);

    void showErrorBanner(
        const QString& code,
        const QString& message,
        const QString& failedUrl = {},
        int statusCode = 0);

    Q_INVOKABLE void dismissSheet();
    Q_INVOKABLE void dismissFullScreenCover();
    Q_INVOKABLE void dismissErrorBanner();
    void clear();
    void shrinkSnapshots();

signals:
    void navigationChanged();
    void presentationChanged();
    void errorBannerChanged();

private:
    QVector<NavigationStackEntry> m_stack;
    fyre::bridge::PresentationHint m_lastHint = fyre::bridge::PresentationHint::None;
    quint64 m_transitionVersion = 0;

    QVariantMap m_activeSheet;
    QVariantMap m_activeFullScreenCover;
    QVariantMap m_errorBanner;

    using LruList = std::list<std::pair<std::string, QVariantMap>>;
    mutable LruList m_frozenLru;
    mutable std::unordered_map<std::string, LruList::iterator> m_frozenIndex;
};

} // namespace fyre::qt
