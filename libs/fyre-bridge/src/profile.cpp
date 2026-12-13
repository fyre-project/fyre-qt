#include "fyre/bridge/profile.h"

#include "crane_wire_codec.h"
#include "fyre/bridge/types.h"

#include <QLocale>
#include <QSysInfo>
#include <QTimeZone>

#include <cmath>

namespace fyre::bridge {

namespace {

std::optional<bool> parseBool(QStringView value) {
    const QString lowered = value.trimmed().toString().toLower();
    if (lowered == QLatin1StringView("true") || lowered == QLatin1StringView("1")) {
        return true;
    }
    if (lowered == QLatin1StringView("false") || lowered == QLatin1StringView("0")) {
        return false;
    }
    return std::nullopt;
}

} // namespace

QString toWireString(TargetPlatform platform) {
    switch (platform) {
    case TargetPlatform::Omarchy:
        return QStringLiteral("omarchy");
    case TargetPlatform::Kde:
        return QStringLiteral("kde");
    case TargetPlatform::Gnome:
        return QStringLiteral("gnome");
    case TargetPlatform::Wayland:
        return QStringLiteral("wayland");
    case TargetPlatform::MacOS:
        return QStringLiteral("macos");
    case TargetPlatform::Windows:
        return QStringLiteral("windows");
    case TargetPlatform::Embedded:
        return QStringLiteral("embedded");
    }
    return QStringLiteral("wayland");
}

std::optional<TargetPlatform> targetPlatformFromString(QStringView value) {
    const QString lowered = value.trimmed().toString().toLower();
    if (lowered == QLatin1StringView("omarchy")) {
        return TargetPlatform::Omarchy;
    }
    if (lowered == QLatin1StringView("kde")) {
        return TargetPlatform::Kde;
    }
    if (lowered == QLatin1StringView("gnome")) {
        return TargetPlatform::Gnome;
    }
    if (lowered == QLatin1StringView("wayland")) {
        return TargetPlatform::Wayland;
    }
    if (lowered == QLatin1StringView("macos")) {
        return TargetPlatform::MacOS;
    }
    if (lowered == QLatin1StringView("windows")) {
        return TargetPlatform::Windows;
    }
    if (lowered == QLatin1StringView("embedded")) {
        return TargetPlatform::Embedded;
    }
    return std::nullopt;
}

QString toWireString(ColorScheme scheme) {
    switch (scheme) {
    case ColorScheme::Dark:
        return QStringLiteral("dark");
    case ColorScheme::Light:
        return QStringLiteral("light");
    }
    return QStringLiteral("dark");
}

std::optional<ColorScheme> colorSchemeFromString(QStringView value) {
    const QString lowered = value.trimmed().toString().toLower();
    if (lowered == QLatin1StringView("dark")) {
        return ColorScheme::Dark;
    }
    if (lowered == QLatin1StringView("light")) {
        return ColorScheme::Light;
    }
    return std::nullopt;
}

QString toWireString(OmarchyTheme theme) {
    switch (theme) {
    case OmarchyTheme::TokyoNight:
        return QStringLiteral("tokyo-night");
    case OmarchyTheme::Catppuccin:
        return QStringLiteral("catppuccin");
    case OmarchyTheme::Nord:
        return QStringLiteral("nord");
    case OmarchyTheme::Gruvbox:
        return QStringLiteral("gruvbox");
    case OmarchyTheme::Everforest:
        return QStringLiteral("everforest");
    case OmarchyTheme::SystemLight:
        return QStringLiteral("system-light");
    }
    return QStringLiteral("tokyo-night");
}

std::optional<OmarchyTheme> omarchyThemeFromString(QStringView value) {
    const QString lowered = value.trimmed().toString().toLower();
    if (lowered == QLatin1StringView("tokyo-night") || lowered == QLatin1StringView("tokyonight")) {
        return OmarchyTheme::TokyoNight;
    }
    if (lowered == QLatin1StringView("catppuccin")) {
        return OmarchyTheme::Catppuccin;
    }
    if (lowered == QLatin1StringView("nord")) {
        return OmarchyTheme::Nord;
    }
    if (lowered == QLatin1StringView("gruvbox")) {
        return OmarchyTheme::Gruvbox;
    }
    if (lowered == QLatin1StringView("everforest")) {
        return OmarchyTheme::Everforest;
    }
    if (lowered == QLatin1StringView("system-light") || lowered == QLatin1StringView("systemlight")) {
        return OmarchyTheme::SystemLight;
    }
    return std::nullopt;
}

QString ClientProfile::acceptHeader() const {
    detail::WireEncoder enc;
    enc.writeClientProfile(detail::toWireClientProfile(*this));

    detail::OwnedCraneBytes formatted;
    const crane_mock_status status = crane_accept_format(enc.view(), formatted.outPtr());
    if (status != CRANE_MOCK_OK) {
        return {};
    }
    return formatted.toQString();
}

std::optional<ClientProfile> ClientProfile::parseAcceptHeader(QStringView header) {
    const QByteArray headerUtf8 = header.trimmed().toUtf8();
    if (headerUtf8.isEmpty()) {
        return std::nullopt;
    }

    const QByteArray dialectUtf8 = QString(kDialectName).toUtf8();
    detail::OwnedCraneBytes profileWire;
    double quality = 0.0;

    const crane_mock_status status = crane_accept_parse_detailed(
        detail::asCraneBytes(headerUtf8),
        detail::asCraneBytes(dialectUtf8),
        profileWire.outPtr(),
        &quality);
    if (status != CRANE_MOCK_OK || !std::isfinite(quality) || quality <= 0.0) {
        return std::nullopt;
    }

    detail::WireDecoder dec(profileWire.view());
    detail::WireClientProfile wireProfile;
    if (!dec.readClientProfile(wireProfile)) {
        return std::nullopt;
    }

    ClientProfile profile;
    profile.dialect = QString(kDialectName);

    for (const auto& kv : wireProfile.params) {
        const QString key = kv.key.trimmed().toLower();
        const QString& val = kv.value;

        if (key == QLatin1StringView("target")) {
            const auto parsedTarget = targetPlatformFromString(val);
            if (!parsedTarget.has_value()) {
                return std::nullopt;
            }
            profile.target = *parsedTarget;
        } else if (key == QLatin1StringView("compositor")) {
            profile.compositor = val;
        } else if (key == QLatin1StringView("color-scheme")) {
            const auto parsedScheme = colorSchemeFromString(val);
            if (!parsedScheme.has_value()) {
                return std::nullopt;
            }
            profile.colorScheme = *parsedScheme;
        } else if (key == QLatin1StringView("theme")) {
            const auto parsedTheme = omarchyThemeFromString(val);
            if (!parsedTheme.has_value()) {
                return std::nullopt;
            }
            profile.theme = *parsedTheme;
        } else if (key == QLatin1StringView("tiling")) {
            const auto parsedBool = parseBool(val);
            if (!parsedBool.has_value()) {
                return std::nullopt;
            }
            profile.tiling = *parsedBool;
        } else if (key == QLatin1StringView("scale")) {
            bool ok = false;
            const double s = val.toDouble(&ok);
            if (!ok || !std::isfinite(s) || s <= 0.0) {
                return std::nullopt;
            }
            profile.scale = s;
        } else if (key == QLatin1StringView("width")) {
            bool ok = false;
            const int w = val.toInt(&ok);
            if (!ok || w <= 0) {
                return std::nullopt;
            }
            profile.width = w;
        } else if (key == QLatin1StringView("height")) {
            bool ok = false;
            const int h = val.toInt(&ok);
            if (!ok || h <= 0) {
                return std::nullopt;
            }
            profile.height = h;
        } else if (key == QLatin1StringView("reduced-motion")) {
            const auto parsedBool = parseBool(val);
            if (!parsedBool.has_value()) {
                return std::nullopt;
            }
            profile.reducedMotion = *parsedBool;
        } else if (key == QLatin1StringView("locale")) {
            profile.locale = val;
        } else if (key == QLatin1StringView("os")) {
            profile.osVersion = val;
        } else if (key == QLatin1StringView("input")) {
            profile.input = val;
        } else if (key == QLatin1StringView("orientation")) {
            profile.orientation = val;
        } else if (key == QLatin1StringView("contrast")) {
            profile.contrast = val;
        } else if (key == QLatin1StringView("dir")) {
            profile.dir = val;
        } else if (key == QLatin1StringView("tz")) {
            profile.tz = val;
        } else if (key == QLatin1StringView("calendar")) {
            profile.calendar = val;
        } else if (key == QLatin1StringView("measure")) {
            profile.measure = val;
        } else if (key == QLatin1StringView("hour-cycle")) {
            profile.hourCycle = val;
        }
    }

    return profile;
}

ClientProfile ClientProfile::omarchyDefault() {
    ClientProfile p;
    p.dialect = QString(kDialectName);
    p.target = TargetPlatform::Omarchy;
    p.compositor = QStringLiteral("hyprland");
    p.colorScheme = ColorScheme::Dark;
    p.theme = OmarchyTheme::TokyoNight;
    p.tiling = true;
    p.scale = 1.0;
    p.width = 1440;
    p.height = 900;
    p.reducedMotion = false;
    p.locale = QStringLiteral("en-US");
    p.osVersion = QStringLiteral("omarchy-4");
    return p;
}

ClientProfile ClientProfile::kdeDefault() {
    ClientProfile p;
    p.dialect = QString(kDialectName);
    p.target = TargetPlatform::Kde;
    p.compositor = QStringLiteral("kwin");
    p.colorScheme = ColorScheme::Dark;
    p.theme = OmarchyTheme::TokyoNight;
    p.tiling = false;
    p.scale = 1.25;
    p.width = 1600;
    p.height = 960;
    p.reducedMotion = false;
    p.locale = QStringLiteral("en-US");
    p.osVersion = QStringLiteral("plasma-6");
    return p;
}

ClientProfile ClientProfile::macosDefault() {
    ClientProfile p;
    p.dialect = QString(kDialectName);
    p.target = TargetPlatform::MacOS;
    p.compositor = QStringLiteral("quartz");
    p.colorScheme = ColorScheme::Light;
    p.theme = OmarchyTheme::SystemLight;
    p.tiling = false;
    p.scale = 2.0;
    p.width = 1440;
    p.height = 900;
    p.reducedMotion = false;
    p.locale = QStringLiteral("en-US");
    p.osVersion = QStringLiteral("macOS-15");
    return p;
}

ClientProfile ClientProfile::windowsDefault() {
    ClientProfile p;
    p.dialect = QString(kDialectName);
    p.target = TargetPlatform::Windows;
    p.compositor = QStringLiteral("dwm");
    p.colorScheme = ColorScheme::Dark;
    p.theme = OmarchyTheme::TokyoNight;
    p.tiling = false;
    p.scale = 1.5;
    p.width = 1440;
    p.height = 900;
    p.reducedMotion = false;
    p.locale = QStringLiteral("en-US");
    p.osVersion = QStringLiteral("windows-11");
    return p;
}

ClientProfile ClientProfile::detectCurrentHost() {
    ClientProfile p;
    p.dialect = QString(kDialectName);

    const QLocale sysLocale = QLocale::system();
    p.locale = sysLocale.bcp47Name();
    if (p.locale.isEmpty()) {
        p.locale = QStringLiteral("en-US");
    }
    p.dir = (sysLocale.textDirection() == Qt::RightToLeft) ? QStringLiteral("rtl") : QStringLiteral("ltr");
    const QByteArray tzId = QTimeZone::systemTimeZoneId();
    p.tz = tzId.isEmpty() ? QStringLiteral("UTC") : QString::fromUtf8(tzId);
    p.calendar = QStringLiteral("gregorian");
    switch (sysLocale.measurementSystem()) {
    case QLocale::ImperialUSSystem:
        p.measure = QStringLiteral("us");
        break;
    case QLocale::ImperialUKSystem:
        p.measure = QStringLiteral("uk");
        break;
    case QLocale::MetricSystem:
    default:
        p.measure = QStringLiteral("metric");
        break;
    }
    const QString timeFmt = sysLocale.timeFormat(QLocale::ShortFormat);
    p.hourCycle = timeFmt.contains(u'A', Qt::CaseInsensitive) ? QStringLiteral("h12") : QStringLiteral("h23");
    p.orientation = (p.width >= p.height) ? QStringLiteral("landscape") : QStringLiteral("portrait");
    p.input = QStringLiteral("mouse");
    p.contrast = QStringLiteral("normal");

#if defined(Q_OS_MACOS)
    p.target = TargetPlatform::MacOS;
    p.compositor = QStringLiteral("quartz");
    p.tiling = false;
    p.osVersion = QStringLiteral("macOS-%1").arg(QSysInfo::productVersion());
#elif defined(Q_OS_WIN)
    p.target = TargetPlatform::Windows;
    p.compositor = QStringLiteral("dwm");
    p.tiling = false;
    p.osVersion = QStringLiteral("windows-%1").arg(QSysInfo::productVersion());
#else
    const QString desktop = qEnvironmentVariable("XDG_CURRENT_DESKTOP").toLower();
    const bool hasHyprland = !qEnvironmentVariable("HYPRLAND_INSTANCE_SIGNATURE").isEmpty();
    const bool hasOmarchy = !qEnvironmentVariable("OMARCHY_PATH").isEmpty()
        || desktop.contains(QStringLiteral("hyprland"));
    if (hasHyprland || hasOmarchy) {
        p.target = TargetPlatform::Omarchy;
        p.compositor = QStringLiteral("hyprland");
        p.tiling = true;
    } else if (desktop.contains(QStringLiteral("kde"))) {
        p.target = TargetPlatform::Kde;
        p.compositor = QStringLiteral("kwin");
        p.tiling = false;
    } else if (desktop.contains(QStringLiteral("gnome"))) {
        p.target = TargetPlatform::Gnome;
        p.compositor = QStringLiteral("mutter");
        p.tiling = false;
    } else {
        p.target = TargetPlatform::Wayland;
        p.compositor = qEnvironmentVariable("WAYLAND_DISPLAY").isEmpty()
            ? QStringLiteral("x11")
            : QStringLiteral("wayland");
        p.tiling = false;
    }
    p.osVersion = QStringLiteral("%1-%2").arg(QSysInfo::productType(), QSysInfo::productVersion());
#endif

    return p;
}

} // namespace fyre::bridge
