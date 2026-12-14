#include "fyre/qt/fyre_navigation.h"

#include "fyre/qt/fyre_diagnostics.h"

namespace fyre::qt {

using fyre::bridge::DiagnosticSeverity;
using fyre::bridge::NavigationEvent;
using fyre::bridge::NavigationEventKind;
using fyre::bridge::PresentationHint;

QVariantMap NavigationStackEntry::toVariantMap() const {
    return QVariantMap{
        {QStringLiteral("url"), url},
        {QStringLiteral("title"), title},
        {QStringLiteral("entryIndex"), entryIndex},
        {QStringLiteral("entryKey"), entryKey},
        {QStringLiteral("presentationHint"), fyre::bridge::toWireString(presentationHint)},
        {QStringLiteral("hasSnapshot"), !frozenSnapshot.isEmpty()},
    };
}

FyreNavigationCoordinator::FyreNavigationCoordinator(QObject* parent)
    : QObject(parent) {
    m_activeSheet.insert(QStringLiteral("active"), false);
    m_activeFullScreenCover.insert(QStringLiteral("active"), false);
    m_errorBanner.insert(QStringLiteral("active"), false);
}

QVariantList FyreNavigationCoordinator::stackEntriesVariant() const {
    QVariantList list;
    list.reserve(m_stack.size());
    for (const auto& entry : m_stack) {
        list.append(entry.toVariantMap());
    }
    return list;
}

void FyreNavigationCoordinator::recordFrozenSnapshot(const QString& entryKey, const QVariantMap& snapshot) {
    if (entryKey.isEmpty() || snapshot.isEmpty()) {
        return;
    }
    QVariantMap frozen = snapshot;
    frozen.insert(QStringLiteral("isFrozenSnapshot"), true);
    const std::string key = entryKey.toStdString();

    if (const auto it = m_frozenIndex.find(key); it != m_frozenIndex.end()) {
        it->second->second = std::move(frozen);
        m_frozenLru.splice(m_frozenLru.begin(), m_frozenLru, it->second);
    } else {
        if (m_frozenLru.size() >= kMaxFrozenSnapshots) {
            const auto& oldest = m_frozenLru.back();
            m_frozenIndex.erase(oldest.first);
            m_frozenLru.pop_back();
        }
        m_frozenLru.emplace_front(key, std::move(frozen));
        m_frozenIndex.emplace(key, m_frozenLru.begin());
    }
}

QVariantMap FyreNavigationCoordinator::frozenSnapshotForKey(const QString& entryKey) const {
    const auto it = m_frozenIndex.find(entryKey.toStdString());
    if (it == m_frozenIndex.end()) {
        return {};
    }
    m_frozenLru.splice(m_frozenLru.begin(), m_frozenLru, it->second);
    return it->second->second;
}

void FyreNavigationCoordinator::applyNavigationEvent(
    const NavigationEvent& event,
    const QVariantMap& previousRootSnapshot,
    const QVariantMap& newRootSnapshot) {
    if (event.kind == NavigationEventKind::Started) {
        return;
    }

    if (event.kind == NavigationEventKind::Failed) {
        const QString code = event.isOffline
            ? QString(DiagnosticCodes::kNavigationRouteFailed)
            : (event.statusCode == 404 || event.statusCode >= 400
                   ? QString(DiagnosticCodes::kNavigationRouteFailed)
                   : QString(DiagnosticCodes::kNavigationBlocked));
        showErrorBanner(code, event.errorMessage, event.path, event.statusCode);
        return;
    }

    // Clear error banner upon successful commit
    if (m_errorBanner.value(QStringLiteral("active")).toBool()) {
        dismissErrorBanner();
    }

    const QString key = event.entryKey.isEmpty()
        ? QStringLiteral("%1#%2").arg(event.path).arg(event.entryIndex)
        : event.entryKey;

    if (!m_stack.isEmpty() && !previousRootSnapshot.isEmpty()) {
        m_stack.back().frozenSnapshot = previousRootSnapshot;
        recordFrozenSnapshot(m_stack.back().entryKey, previousRootSnapshot);
    }

    const PresentationHint hint = event.presentationHint;
    m_lastHint = hint;

    if (hint == PresentationHint::Sheet) {
        m_activeSheet = QVariantMap{
            {QStringLiteral("active"), true},
            {QStringLiteral("url"), event.path},
            {QStringLiteral("title"), event.title.isEmpty() ? event.path : event.title},
            {QStringLiteral("entryKey"), key},
            {QStringLiteral("snapshot"), newRootSnapshot},
        };
        emit presentationChanged();
        return;
    }

    if (hint == PresentationHint::FullScreenCover) {
        m_activeFullScreenCover = QVariantMap{
            {QStringLiteral("active"), true},
            {QStringLiteral("url"), event.path},
            {QStringLiteral("title"), event.title.isEmpty() ? event.path : event.title},
            {QStringLiteral("entryKey"), key},
            {QStringLiteral("snapshot"), newRootSnapshot},
        };
        emit presentationChanged();
        return;
    }

    NavigationStackEntry entry;
    entry.url = event.path;
    entry.title = event.title.isEmpty() ? event.path : event.title;
    entry.entryIndex = event.entryIndex;
    entry.entryKey = key;
    entry.presentationHint = hint;

    if (hint == PresentationHint::PopToRoot) {
        m_stack.clear();
        m_stack.append(std::move(entry));
        if (m_activeSheet.value(QStringLiteral("active")).toBool()) {
            dismissSheet();
        }
        if (m_activeFullScreenCover.value(QStringLiteral("active")).toBool()) {
            dismissFullScreenCover();
        }
    } else if (hint == PresentationHint::Replace) {
        if (m_stack.isEmpty()) {
            m_stack.append(std::move(entry));
        } else if (event.entryIndex >= 0 && event.entryIndex < m_stack.back().entryIndex) {
            const qsizetype targetSize = std::max<qsizetype>(1, static_cast<qsizetype>(event.entryIndex) + 1);
            while (m_stack.size() > targetSize) {
                m_stack.removeLast();
            }
            m_stack.back() = std::move(entry);
        } else if (event.entryIndex > m_stack.back().entryIndex) {
            m_stack.append(std::move(entry));
        } else {
            m_stack.back() = std::move(entry);
        }
    } else {
        // Push or None
        m_stack.append(std::move(entry));
    }

    ++m_transitionVersion;
    emit navigationChanged();
}

void FyreNavigationCoordinator::showErrorBanner(
    const QString& code,
    const QString& message,
    const QString& failedUrl,
    int statusCode) {
    const QString effectiveCode = code.isEmpty() ? QString(DiagnosticCodes::kNavigationRouteFailed) : code;
    FyreDiagnostics::shared().emitDiagnostic(
        DiagnosticSeverity::Warning,
        effectiveCode,
        message.isEmpty() ? QStringLiteral("Navigation failed for '%1'.").arg(failedUrl) : message);

    m_errorBanner = QVariantMap{
        {QStringLiteral("active"), true},
        {QStringLiteral("code"), effectiveCode},
        {QStringLiteral("message"), message},
        {QStringLiteral("failedUrl"), failedUrl},
        {QStringLiteral("statusCode"), statusCode},
    };
    emit errorBannerChanged();
}

void FyreNavigationCoordinator::dismissSheet() {
    if (m_activeSheet.value(QStringLiteral("active")).toBool()) {
        m_activeSheet = QVariantMap{{QStringLiteral("active"), false}};
        emit presentationChanged();
    }
}

void FyreNavigationCoordinator::dismissFullScreenCover() {
    if (m_activeFullScreenCover.value(QStringLiteral("active")).toBool()) {
        m_activeFullScreenCover = QVariantMap{{QStringLiteral("active"), false}};
        emit presentationChanged();
    }
}

void FyreNavigationCoordinator::dismissErrorBanner() {
    if (m_errorBanner.value(QStringLiteral("active")).toBool()) {
        m_errorBanner = QVariantMap{{QStringLiteral("active"), false}};
        emit errorBannerChanged();
    }
}

void FyreNavigationCoordinator::clear() {
    m_stack.clear();
    m_frozenLru.clear();
    m_frozenIndex.clear();
    m_lastHint = PresentationHint::None;
    ++m_transitionVersion;
    dismissSheet();
    dismissFullScreenCover();
    dismissErrorBanner();
    emit navigationChanged();
}

void FyreNavigationCoordinator::shrinkSnapshots() {
    while (m_frozenLru.size() > 4) {
        const auto& oldest = m_frozenLru.back();
        m_frozenIndex.erase(oldest.first);
        m_frozenLru.pop_back();
    }
    emit navigationChanged();
}

} // namespace fyre::qt
