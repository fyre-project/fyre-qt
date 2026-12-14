#pragma once

#include "fyre/qt/fyre_qt_types.h"

#include <QObject>
#include <QPointer>

class QQuickWindow;

namespace fyre::qt {

class FyreEngine;

class FyreEnvironmentMonitor : public QObject {
    Q_OBJECT

public:
    explicit FyreEnvironmentMonitor(FyreEngine* engine, QObject* parent = nullptr);
    ~FyreEnvironmentMonitor() override = default;

    void attachWindow(QQuickWindow* window);
    void setReducedMotion(bool reducedMotion);
    void setHighContrast(bool highContrast);
    // Physical TRBL insets (CSS Environment Variables Level 1) + keyboard height
    void setSafeAreaInsets(
        double top,
        double right,
        double bottom,
        double left,
        double keyboardHeight = 0.0);
    void setStageViewportOwned(bool owned) { m_stageViewportOwned = owned; }
    void syncNow();

    [[nodiscard]] bool reducedMotion() const { return m_reducedMotion; }
    [[nodiscard]] bool highContrast() const { return m_highContrast; }
    [[nodiscard]] double currentRefreshRateHz() const;
    [[nodiscard]] fyre::bridge::CSSEnv cssEnv() const { return m_cssEnv; }

signals:
    void environmentChanged();

private:
    void observeStyleHints();
    void handleViewportChanged();
    void handleSystemColorSchemeChanged(Qt::ColorScheme scheme);

    QPointer<FyreEngine> m_engine;
    QPointer<QQuickWindow> m_window;
    bool m_reducedMotion = false;
    bool m_highContrast = false;
    bool m_stageViewportOwned = false;
    fyre::bridge::CSSEnv m_cssEnv;
};

} // namespace fyre::qt
