#include "fyre/qt/fyre_diagnostics.h"

#include <QMutexLocker>

Q_LOGGING_CATEGORY(fyreQtLog, "fyre.qt")

namespace fyre::qt {

using fyre::bridge::Diagnostic;
using fyre::bridge::DiagnosticSeverity;
using fyre::bridge::NodeId;

FyreDiagnostics& FyreDiagnostics::shared() {
    static FyreDiagnostics instance;
    return instance;
}

bool FyreDiagnostics::emitDiagnostic(
    DiagnosticSeverity severity,
    QAnyStringView code,
    const QString& message,
    std::optional<NodeId> nodeId) {
    return emitDiagnostic(Diagnostic{severity, code.toString(), message, nodeId});
}

bool FyreDiagnostics::emitDiagnostic(const Diagnostic& diag) {
    const QString key = QStringLiteral("%1|%2|%3|%4")
                            .arg(static_cast<int>(diag.severity))
                            .arg(diag.code)
                            .arg(diag.nodeId.has_value() ? QString::number(*diag.nodeId) : QStringLiteral("-"))
                            .arg(diag.message);

    QVector<Sink> sinksCopy;
    {
        QMutexLocker locker(&m_mutex);
        if (m_dedupeSet.contains(key)) {
            ++m_totalSuppressed;
            return false;
        }
        if (m_dedupeOrder.size() >= kDedupeRingCapacity) {
            const QString evicted = m_dedupeOrder.dequeue();
            m_dedupeSet.remove(evicted);
        }
        m_dedupeOrder.enqueue(key);
        m_dedupeSet.insert(key);
        ++m_totalEmitted;

        if (m_recent.size() >= kRecentHistoryCapacity) {
            m_recent.removeFirst();
        }
        m_recent.append(diag);
        sinksCopy = m_sinks.values().toVector();
    }

    switch (diag.severity) {
    case DiagnosticSeverity::Info:
        qCInfo(fyreQtLog).noquote() << QStringLiteral("[%1] %2").arg(diag.code, diag.message);
        break;
    case DiagnosticSeverity::Warning:
        qCDebug(fyreQtLog).noquote() << QStringLiteral("[%1] %2").arg(diag.code, diag.message);
        break;
    case DiagnosticSeverity::Error:
        qCDebug(fyreQtLog).noquote() << QStringLiteral("[ERROR %1] %2").arg(diag.code, diag.message);
        break;
    }

    for (const auto& sink : sinksCopy) {
        if (sink) {
            sink(diag);
        }
    }
    return true;
}

quint64 FyreDiagnostics::addSink(Sink sink) {
    QMutexLocker locker(&m_mutex);
    const quint64 token = m_nextSinkToken++;
    m_sinks.insert(token, std::move(sink));
    return token;
}

void FyreDiagnostics::removeSink(quint64 token) {
    QMutexLocker locker(&m_mutex);
    m_sinks.remove(token);
}

QVector<Diagnostic> FyreDiagnostics::recentDiagnostics() const {
    QMutexLocker locker(&m_mutex);
    return m_recent;
}

QVariantList FyreDiagnostics::recentDiagnosticsVariant() const {
    const auto list = recentDiagnostics();
    QVariantList out;
    out.reserve(list.size());
    for (const auto& d : list) {
        out.append(QVariantMap{
            {QStringLiteral("severity"), fyre::bridge::toWireString(d.severity)},
            {QStringLiteral("code"), d.code},
            {QStringLiteral("message"), d.message},
            {QStringLiteral("nodeId"),
             d.nodeId.has_value() ? QVariant::fromValue(static_cast<qulonglong>(*d.nodeId)) : QVariant()},
        });
    }
    return out;
}

qsizetype FyreDiagnostics::dedupeRingSize() const {
    QMutexLocker locker(&m_mutex);
    return m_dedupeSet.size();
}

quint64 FyreDiagnostics::totalEmittedCount() const {
    QMutexLocker locker(&m_mutex);
    return m_totalEmitted;
}

quint64 FyreDiagnostics::totalSuppressedCount() const {
    QMutexLocker locker(&m_mutex);
    return m_totalSuppressed;
}

void FyreDiagnostics::clear() {
    QMutexLocker locker(&m_mutex);
    m_dedupeOrder.clear();
    m_dedupeSet.clear();
    m_recent.clear();
    m_totalEmitted = 0;
    m_totalSuppressed = 0;
}

} // namespace fyre::qt
