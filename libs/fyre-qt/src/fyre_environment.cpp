#include "fyre/qt/fyre_environment.h"

#include "fyre/qt/fyre_engine.h"

#include <QGuiApplication>
#include <QLocale>
#include <QQuickWindow>
#include <QScreen>
#include <QStyleHints>
#include <QTimeZone>

#include <algorithm>
#include <cmath>

namespace fyre::qt {

using fyre::bridge::ColorScheme;
using fyre::bridge::TabId;
using fyre::bridge::UserPreferences;
using fyre::bridge::ViewportMetrics;

FyreEnvironmentMonitor::FyreEnvironmentMonitor(FyreEngine* engine, QObject* parent)
    : QObject(parent)
    , m_engine(engine) {
    observeStyleHints();
}

void FyreEnvironmentMonitor::observeStyleHints() {
    if (QGuiApplication::instance() == nullptr) {
        return;
    }
    if (QStyleHints* hints = QGuiApplication::styleHints()) {
        connect(hints, &QStyleHints::colorSchemeChanged, this, [this](Qt::ColorScheme scheme) {
            handleSystemColorSchemeChanged(scheme);
        });
    }
}

void FyreEnvironmentMonitor::attachWindow(QQuickWindow* window) {
    if (m_window == window) {
        return;
    }
    m_window = window;
    if (m_window != nullptr) {
        connect(m_window, &QWindow::widthChanged, this, [this](int) { handleViewportChanged(); });
        connect(m_window, &QWindow::heightChanged, this, [this](int) { handleViewportChanged(); });
        connect(m_window, &QWindow::screenChanged, this, [this](QScreen*) { handleViewportChanged(); });
        connect(m_window, &QWindow::visibleChanged, this, [this](bool visible) {
            if (m_engine != nullptr && m_engine->host() != nullptr) {
                for (TabId tid : m_engine->openTabIds()) {
                    m_engine->host()->setVisibility(tid, visible);
                }
            }
        });
        handleViewportChanged();
    }
}

double FyreEnvironmentMonitor::currentRefreshRateHz() const {
    if (m_window != nullptr) {
        if (QScreen* scr = m_window->screen()) {
            const double rate = scr->refreshRate();
            if (std::isfinite(rate) && rate >= 24.0) {
                return rate;
            }
        }
    }
    if (QScreen* primary = QGuiApplication::primaryScreen()) {
        const double rate = primary->refreshRate();
        if (std::isfinite(rate) && rate >= 24.0) {
            return rate;
        }
    }
    return 60.0;
}

void FyreEnvironmentMonitor::setReducedMotion(bool reducedMotion) {
    if (m_reducedMotion == reducedMotion) {
        return;
    }
    m_reducedMotion = reducedMotion;
    syncNow();
}

void FyreEnvironmentMonitor::setHighContrast(bool highContrast) {
    if (m_highContrast == highContrast) {
        return;
    }
    m_highContrast = highContrast;
    syncNow();
}

void FyreEnvironmentMonitor::setSafeAreaInsets(
    double top,
    double right,
    double bottom,
    double left,
    double keyboardHeight) {
    m_cssEnv.safeAreaTop = std::max(0.0, std::isfinite(top) ? top : 0.0);
    m_cssEnv.safeAreaRight = std::max(0.0, std::isfinite(right) ? right : 0.0);
    m_cssEnv.safeAreaBottom = std::max(0.0, std::isfinite(bottom) ? bottom : 0.0);
    m_cssEnv.safeAreaLeft = std::max(0.0, std::isfinite(left) ? left : 0.0);
    m_cssEnv.keyboardHeight = std::max(0.0, std::isfinite(keyboardHeight) ? keyboardHeight : 0.0);
    syncNow();
}

void FyreEnvironmentMonitor::handleSystemColorSchemeChanged(Qt::ColorScheme scheme) {
    if (m_engine == nullptr || m_engine->host() == nullptr) {
        return;
    }
    if (m_engine->hasExplicitThemeOverride()) {
        return;
    }

    QtClientProfile profile = m_engine->clientProfile();
    if (scheme == Qt::ColorScheme::Light) {
        profile.colorScheme = QStringLiteral("light");
        profile.omarchyTheme = OmarchyTheme::SystemLight;
    } else if (scheme == Qt::ColorScheme::Dark) {
        profile.colorScheme = QStringLiteral("dark");
        if (profile.omarchyTheme == OmarchyTheme::SystemLight) {
            profile.omarchyTheme = OmarchyTheme::TokyoNight;
        }
    } else {
        return;
    }

    UserPreferences prefs;
    prefs.colorScheme = (profile.colorScheme == QLatin1StringView("light"))
        ? ColorScheme::Light
        : ColorScheme::Dark;
    prefs.reducedMotion = m_reducedMotion;
    prefs.highContrast = m_highContrast;
    m_engine->host()->setPreferences(prefs);
    m_engine->setClientProfile(profile);
    emit environmentChanged();
}

void FyreEnvironmentMonitor::handleViewportChanged() {
    syncNow();
}

void FyreEnvironmentMonitor::syncNow() {
    if (m_engine == nullptr || m_engine->host() == nullptr) {
        return;
    }

    QtClientProfile profile = m_engine->clientProfile();
    profile.reducedMotion = m_reducedMotion;
    profile.highContrast = m_highContrast;

    const double refreshHz = currentRefreshRateHz();
    if (m_window != nullptr) {
        const double dpr = m_window->effectiveDevicePixelRatio();
        if (std::isfinite(dpr) && dpr > 0.0) {
            profile.scaleFactor = dpr;
        }
        if (!m_stageViewportOwned) {
            if (m_window->width() > 0) profile.viewportWidth = m_window->width();
            if (m_window->height() > 0) profile.viewportHeight = m_window->height();
        }
    }

    // Preserve concrete colorScheme (never clobber explicit user theme on resize!)
    UserPreferences prefs;
    prefs.colorScheme = (profile.colorScheme == QLatin1StringView("light"))
        ? ColorScheme::Light
        : ColorScheme::Dark;
    prefs.reducedMotion = m_reducedMotion;
    prefs.highContrast = m_highContrast;

    m_engine->host()->setPreferences(prefs);
    for (TabId tid : m_engine->openTabIds()) {
        if (!m_stageViewportOwned) {
            const ViewportMetrics vp{
                static_cast<double>(profile.viewportWidth),
                static_cast<double>(profile.viewportHeight),
                profile.scaleFactor,
                refreshHz,
            };
            m_engine->host()->setViewport(tid, vp);
        }
        m_engine->host()->setCssEnv(tid, m_cssEnv);
    }
    m_engine->setClientProfile(profile);

    emit environmentChanged();
}

} // namespace fyre::qt
