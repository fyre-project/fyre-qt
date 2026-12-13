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

using fyre::bridge::ClientProfile;
using fyre::bridge::ColorScheme;
using fyre::bridge::OmarchyTheme;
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
        connect(hints, &QStyleHints::colorSchemeChanged, this, [this](Qt::ColorScheme) {
            syncNow();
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
    double bottom,
    double leading,
    double trailing,
    double keyboardBottom) {
    m_cssEnv.safeAreaTop = std::max(0.0, std::isfinite(top) ? top : 0.0);
    m_cssEnv.safeAreaBottom = std::max(0.0, std::isfinite(bottom) ? bottom : 0.0);
    m_cssEnv.safeAreaLeading = std::max(0.0, std::isfinite(leading) ? leading : 0.0);
    m_cssEnv.safeAreaTrailing = std::max(0.0, std::isfinite(trailing) ? trailing : 0.0);
    m_cssEnv.keyboardInsetBottom = std::max(0.0, std::isfinite(keyboardBottom) ? keyboardBottom : 0.0);
    syncNow();
}

void FyreEnvironmentMonitor::setPreferredTextScale(double scale) {
    m_cssEnv.preferredTextScale = (std::isfinite(scale) && scale > 0.25) ? std::clamp(scale, 0.5, 4.0) : 1.0;
    syncNow();
}

void FyreEnvironmentMonitor::handleViewportChanged() {
    syncNow();
}

void FyreEnvironmentMonitor::syncNow() {
    if (m_engine == nullptr || m_engine->host() == nullptr) {
        return;
    }

    ClientProfile profile = m_engine->host()->clientProfile();
    profile.reducedMotion = m_reducedMotion;
    profile.contrast = m_highContrast ? QStringLiteral("high") : QStringLiteral("normal");

    const QLocale sysLocale = QLocale::system();
    if (!sysLocale.bcp47Name().isEmpty()) {
        profile.locale = sysLocale.bcp47Name();
    }
    profile.dir = (sysLocale.textDirection() == Qt::RightToLeft) ? QStringLiteral("rtl") : QStringLiteral("ltr");
    const QByteArray tzId = QTimeZone::systemTimeZoneId();
    if (!tzId.isEmpty()) {
        profile.tz = QString::fromUtf8(tzId);
    }
    switch (sysLocale.measurementSystem()) {
    case QLocale::ImperialUSSystem: profile.measure = QStringLiteral("us"); break;
    case QLocale::ImperialUKSystem: profile.measure = QStringLiteral("uk"); break;
    case QLocale::MetricSystem: default: profile.measure = QStringLiteral("metric"); break;
    }
    const QString tFmt = sysLocale.timeFormat(QLocale::ShortFormat);
    profile.hourCycle = tFmt.contains(u'A', Qt::CaseInsensitive) ? QStringLiteral("h12") : QStringLiteral("h23");

    double refreshHz = 60.0;
    if (m_window != nullptr) {
        if (m_window->width() > 0) profile.width = m_window->width();
        if (m_window->height() > 0) profile.height = m_window->height();
        const double dpr = m_window->effectiveDevicePixelRatio();
        if (std::isfinite(dpr) && dpr > 0.0) {
            profile.scale = dpr;
        }
        if (QScreen* scr = m_window->screen()) {
            const double rate = scr->refreshRate();
            if (std::isfinite(rate) && rate >= 24.0) {
                refreshHz = rate;
            }
        }
    }
    profile.orientation = (profile.width >= profile.height) ? QStringLiteral("landscape") : QStringLiteral("portrait");

    if (QGuiApplication::instance() != nullptr) {
        if (const QStyleHints* hints = QGuiApplication::styleHints()) {
            if (hints->colorScheme() == Qt::ColorScheme::Light) {
                profile.colorScheme = ColorScheme::Light;
            } else if (hints->colorScheme() == Qt::ColorScheme::Dark) {
                profile.colorScheme = ColorScheme::Dark;
            }
        }
    }

    UserPreferences prefs;
    prefs.colorScheme = (profile.colorScheme == ColorScheme::Dark) ? 1u : 0u;
    prefs.reducedMotion = m_reducedMotion;
    prefs.highContrast = m_highContrast;

    ViewportMetrics vp{
        static_cast<double>(profile.width),
        static_cast<double>(profile.height),
        profile.scale,
        refreshHz,
    };

    m_engine->host()->setPreferences(prefs);
    for (TabId tid : m_engine->openTabIds()) {
        m_engine->host()->setViewport(tid, vp);
        m_engine->host()->setCssEnv(tid, m_cssEnv);
    }
    m_engine->setClientProfile(profile);

    emit environmentChanged();
}

} // namespace fyre::qt
