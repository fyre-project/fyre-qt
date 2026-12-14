#pragma once

#include "fyre/qt/fyre_engine.h"
#include "fyre/showcase/showcase_route.h"

#include <QHash>
#include <QObject>
#include <QString>
#include <QVariantList>
#include <QVariantMap>

#include <functional>
#include <memory>

namespace fyre::showcase {

class ShowcaseController : public QObject {
    Q_OBJECT

    Q_PROPERTY(fyre::qt::FyreEngine* engine READ engine CONSTANT)
    Q_PROPERTY(fyre::qt::FyreTabSession* session READ session CONSTANT)
    Q_PROPERTY(QVariantList routes READ routes CONSTANT)
    Q_PROPERTY(QString activeRoutePath READ activeRoutePath NOTIFY activeRouteChanged)
    Q_PROPERTY(QString activeRouteTitle READ activeRouteTitle NOTIFY activeRouteChanged)
    Q_PROPERTY(QString activeRouteSubtitle READ activeRouteSubtitle NOTIFY activeRouteChanged)
    Q_PROPERTY(QString themeId READ themeId NOTIFY themeChanged)
    Q_PROPERTY(QVariantMap theme READ theme NOTIFY themeChanged)
    Q_PROPERTY(QVariantList availableThemes READ availableThemes CONSTANT)
    Q_PROPERTY(QString targetPlatform READ targetPlatform NOTIFY profileChanged)
    Q_PROPERTY(QString acceptHeader READ acceptHeader NOTIFY profileChanged)
    Q_PROPERTY(QString currentVmlSource READ currentVmlSource NOTIFY sourceChanged)
    Q_PROPERTY(QString qtVssSource READ qtVssSource CONSTANT)
    Q_PROPERTY(QString tokensVssSource READ tokensVssSource CONSTANT)
    Q_PROPERTY(QString currentManifestJson READ currentManifestJson NOTIFY sourceChanged)
    Q_PROPERTY(bool reducedMotion READ reducedMotion NOTIFY lifecycleStateChanged)
    Q_PROPERTY(double lastCommitMs READ lastCommitMs NOTIFY telemetryChanged)
    Q_PROPERTY(int totalCommits READ totalCommits NOTIFY telemetryChanged)
    Q_PROPERTY(bool simulatedOffline READ simulatedOffline NOTIFY lifecycleStateChanged)
    Q_PROPERTY(double benchmarkP50Ms READ benchmarkP50Ms NOTIFY benchmarkChanged)
    Q_PROPERTY(double benchmarkP95Ms READ benchmarkP95Ms NOTIFY benchmarkChanged)
    Q_PROPERTY(double benchmarkTotalMs READ benchmarkTotalMs NOTIFY benchmarkChanged)

public:
    explicit ShowcaseController(QObject* parent = nullptr);
    ~ShowcaseController() override;

    [[nodiscard]] fyre::qt::FyreEngine* engine() const { return m_engine.get(); }
    [[nodiscard]] fyre::qt::FyreTabSession* session() const { return m_session; }
    [[nodiscard]] fyre::bridge::LocalVmlMockHost* host() const { return m_host.get(); }

    [[nodiscard]] QVariantList routes() const { return allShowcaseRoutesVariant(); }
    [[nodiscard]] QString activeRoutePath() const { return m_activeRoutePath; }
    [[nodiscard]] QString activeRouteTitle() const;
    [[nodiscard]] QString activeRouteSubtitle() const;
    [[nodiscard]] QString themeId() const { return m_engine->themeId(); }
    [[nodiscard]] QVariantMap theme() const { return m_engine->theme(); }
    [[nodiscard]] QVariantList availableThemes() const { return m_engine->availableThemes(); }
    [[nodiscard]] QString targetPlatform() const;
    [[nodiscard]] QString acceptHeader() const { return m_engine->acceptHeader(); }

    [[nodiscard]] QString currentVmlSource() const { return m_currentVmlSource; }
    [[nodiscard]] QString qtVssSource() const;
    [[nodiscard]] QString tokensVssSource() const;
    [[nodiscard]] QString currentManifestJson() const;
    [[nodiscard]] bool reducedMotion() const;

    [[nodiscard]] double lastCommitMs() const { return m_lastCommitMs; }
    [[nodiscard]] int totalCommits() const { return m_totalCommits; }
    [[nodiscard]] bool simulatedOffline() const;

    [[nodiscard]] double benchmarkP50Ms() const { return m_benchP50Ms; }
    [[nodiscard]] double benchmarkP95Ms() const { return m_benchP95Ms; }
    [[nodiscard]] double benchmarkTotalMs() const { return m_benchTotalMs; }

    Q_INVOKABLE void selectRoute(const QString& path);
    Q_INVOKABLE void reloadCurrent();
    Q_INVOKABLE void setTheme(const QString& themeId);
    Q_INVOKABLE void setTargetPlatform(const QString& target);
    Q_INVOKABLE void setSimulatedOffline(bool offline);
    Q_INVOKABLE void simulateLifecycleState(const QString& state);
    Q_INVOKABLE void setReducedMotion(bool reduced);
    Q_INVOKABLE QString highlightSourceHtml(const QString& source, const QString& kind) const;
    Q_INVOKABLE QString lineNumbersText(const QString& source) const;
    Q_INVOKABLE bool copySourceToClipboard(const QString& text) const;
    Q_INVOKABLE void runBenchmarkBurst();

    // Direct test helpers
    [[nodiscard]] bool activateElementById(QStringView htmlId);
    [[nodiscard]] bool editControlById(QStringView htmlId, const QString& kind, const QVariant& value);

signals:
    void activeRouteChanged();
    void themeChanged();
    void profileChanged();
    void sourceChanged();
    void telemetryChanged();
    void lifecycleStateChanged();
    void benchmarkChanged();

private:
    void registerAllRoutesAndStylesheets();
    void requestDialog(
        fyre::bridge::TabId tabId,
        fyre::bridge::DialogKind kind,
        const QString& title,
        const QString& message,
        const QString& defaultText = {},
        std::function<void(const fyre::bridge::DialogResponse&)> callback = {});
    void handleInputEvent(const fyre::bridge::InputEvent& event);
    void handleLifecycleAction(const QString& action);
    void emitTextUpdate(QStringView elementId, const QString& newText);
    void emitAttributeUpdate(QStringView elementId, const QString& attrName, const QString& attrValue);
    void syncCounterNodes();
    void syncVssDemoNodes();
    void syncFormSummary();
    void syncIndicatorNodes();
    void syncCollectionFilter();
    void syncAnimationNodes();
    void syncResiliencyFeed();
    void syncDesktopNativeRoute();
    void syncGraphicsControls();
    void syncControlsButtons();

    std::unique_ptr<fyre::bridge::LocalVmlMockHost> m_host;
    std::unique_ptr<fyre::qt::FyreEngine> m_engine;
    fyre::qt::FyreTabSession* m_session = nullptr;

    QString m_activeRoutePath = QStringLiteral("/counter");
    QString m_currentVmlSource;
    double m_lastCommitMs = 0.0;
    int m_totalCommits = 0;

    uint64_t m_nextDialogId = 1;
    QHash<uint64_t, std::function<void(const fyre::bridge::DialogResponse&)>> m_dialogCallbacks;

    // Interactive screen state
    int m_counterValue = 0;
    int m_counterOps = 0;

    bool m_vssCompact = false;
    bool m_vssHighlight = false;
    bool m_vssResetDemo = false;

    QString m_formName = QStringLiteral("Ada Lovelace");
    QString m_formPassphrase = QStringLiteral("omarchy-4");
    QString m_formNotes = QStringLiteral("Native Qt Quick over Hyprland Wayland.");
    bool m_formLayerShell = true;
    bool m_formAutoReconnect = true;
    QString m_formPreset = QStringLiteral("Tokyo Night");
    int m_formOpacity = 92;
    int m_formThreads = 4;

    double m_progressValue = 0.40;
    bool m_busyRunning = true;

    QString m_collectionFilter = QStringLiteral("all");

    bool m_raceActive = false;
    bool m_cardFlipped = false;
    bool m_phaseRunning = true;
    int m_animCounterVal = 1200;
    bool m_drawerExpanded = true;

    bool m_navModalOpen = false;
    QString m_controlsDialogResult = QStringLiteral("No dialog triggered yet.");
    int m_controlsBtnClicks = 0;
    QString m_controlsLastBtn;

    QString m_gfxRenderer = QStringLiteral("Metal");
    QString m_gfxDate = QStringLiteral("2026-12-13");
    QString m_gfxColor = QStringLiteral("#7aa2f7");
    int m_gfxWorkers = 4;

    fyre::bridge::NodeId m_nextDynamicNodeId = 50000;
    QVector<fyre::bridge::NodeId> m_injectedFaultIds;

    double m_benchP50Ms = 0.0;
    double m_benchP95Ms = 0.0;
    double m_benchTotalMs = 0.0;
    int m_benchRuns = 0;
};

} // namespace fyre::showcase
