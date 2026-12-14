#pragma once

#include "fyre/qt/fyre_qt_types.h"

#include <QAnyStringView>
#include <QHash>
#include <QLoggingCategory>
#include <QMutex>
#include <QQueue>
#include <QSet>
#include <QString>
#include <QVariantList>
#include <QVector>

#include <functional>
#include <optional>

Q_DECLARE_LOGGING_CATEGORY(fyreQtLog)

namespace fyre::qt {

namespace DiagnosticCodes {
inline constexpr QLatin1StringView kUnknownTag{"FYRE-TAG-001"};
inline constexpr QLatin1StringView kCasingTypo{"FYRE-TAG-002"};
inline constexpr QLatin1StringView kInvalidTagRegistration{"FYRE-TAG-003"};
inline constexpr QLatin1StringView kReservedEnvelopeTag{"FYRE-TAG-004"};
inline constexpr QLatin1StringView kViewFaultIsolated{"FYRE-VIEW-001"};
inline constexpr QLatin1StringView kViewUnsupportedQmlUrl{"FYRE-VIEW-002"};
inline constexpr QLatin1StringView kUnknownModifier{"FYRE-MOD-001"};
inline constexpr QLatin1StringView kInvalidModifierArg{"FYRE-MOD-002"};
inline constexpr QLatin1StringView kModifierContextOrder{"FYRE-MOD-003"};
inline constexpr QLatin1StringView kModifierSyntaxOrBudget{"FYRE-MOD-004"};
inline constexpr QLatin1StringView kAttributeSanitized{"FYRE-ATTR-001"};
inline constexpr QLatin1StringView kEventPayloadInvalid{"FYRE-EVT-001"};
inline constexpr QLatin1StringView kEventStaleNode{"FYRE-EVT-002"};
inline constexpr QLatin1StringView kNavigationBlocked{"FYRE-NAV-001"};
inline constexpr QLatin1StringView kNavigationBounds{"FYRE-NAV-002"};
inline constexpr QLatin1StringView kNavigationRouteFailed{"FYRE-NAV-003"};
inline constexpr QLatin1StringView kBridgeSequenceGap{"FYRE-BRIDGE-001"};
inline constexpr QLatin1StringView kLifecycleCacheCorrupt{"FYRE-LIFECYCLE-001"};
inline constexpr QLatin1StringView kFontLoadFailed{"FYRE-FONT-001"};
inline constexpr QLatin1StringView kFontUnsupportedFormat{"FYRE-FONT-002"};
inline constexpr QLatin1StringView kConsoleMessage{"FYRE-CONSOLE-001"};
inline constexpr QLatin1StringView kDevToolsUnavailable{"FYRE-DEVTOOLS-001"};
inline constexpr QLatin1StringView kEnvUpdateFailed{"FYRE-ENV-001"};
} // namespace DiagnosticCodes

class FyreDiagnostics {
public:
    static constexpr qsizetype kDedupeRingCapacity = 1024;
    static constexpr qsizetype kRecentHistoryCapacity = 256;

    using Sink = std::function<void(const Diagnostic&)>;

    static FyreDiagnostics& shared();

    // Returns true if emitted (not suppressed as a duplicate in the 1024-entry ring).
    bool emitDiagnostic(
        DiagnosticSeverity severity,
        QAnyStringView code,
        const QString& message,
        std::optional<fyre::bridge::NodeId> nodeId = std::nullopt);

    bool emitDiagnostic(const Diagnostic& diag);

    quint64 addSink(Sink sink);
    void removeSink(quint64 token);

    [[nodiscard]] QVector<Diagnostic> recentDiagnostics() const;
    [[nodiscard]] QVariantList recentDiagnosticsVariant() const;
    [[nodiscard]] qsizetype dedupeRingSize() const;
    [[nodiscard]] quint64 totalEmittedCount() const;
    [[nodiscard]] quint64 totalSuppressedCount() const;

    void clear();

private:
    FyreDiagnostics() = default;

    mutable QMutex m_mutex;
    QQueue<QString> m_dedupeOrder;
    QSet<QString> m_dedupeSet;
    QVector<Diagnostic> m_recent;
    QHash<quint64, Sink> m_sinks;
    quint64 m_nextSinkToken = 1;
    quint64 m_totalEmitted = 0;
    quint64 m_totalSuppressed = 0;
};

} // namespace fyre::qt
