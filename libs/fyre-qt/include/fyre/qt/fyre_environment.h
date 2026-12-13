#pragma once

#include "fyre/bridge/profile.h"
#include "fyre/bridge/types.h"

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
    void setSafeAreaInsets(double top, double bottom, double leading, double trailing, double keyboardBottom = 0.0);
    void setPreferredTextScale(double scale);
    void syncNow();

    [[nodiscard]] bool reducedMotion() const { return m_reducedMotion; }
    [[nodiscard]] bool highContrast() const { return m_highContrast; }
    [[nodiscard]] fyre::bridge::CssEnv cssEnv() const { return m_cssEnv; }

signals:
    void environmentChanged();

private:
    void observeStyleHints();
    void handleViewportChanged();

    QPointer<FyreEngine> m_engine;
    QPointer<QQuickWindow> m_window;
    bool m_reducedMotion = false;
    bool m_highContrast = false;
    fyre::bridge::CssEnv m_cssEnv;
};

} // namespace fyre::qt
