#include "fyre/bridge/profile.h"

#include "fyre/bridge/types.h"

#include <QLocale>
#include <QStringList>
#include <QSysInfo>

#include <cmath>

namespace fyre::bridge {

namespace {

bool isRfc9110Tchar(QChar ch) {
    const ushort u = ch.unicode();
    if ((u >= 'a' && u <= 'z') || (u >= 'A' && u <= 'Z') || (u >= '0' && u <= '9')) {
        return true;
    }
    switch (u) {
    case '!':
    case '#':
    case '$':
    case '%':
    case '&':
    case '\'':
    case '*':
    case '+':
    case '-':
    case '.':
    case '^':
    case '_':
    case '`':
    case '|':
    case '~':
        return true;
    default:
        return false;
    }
}

bool isRfc9110Token(QStringView value) {
    if (value.isEmpty()) {
        return false;
    }
    for (QChar ch : value) {
        if (!isRfc9110Tchar(ch)) {
            return false;
        }
    }
    return true;
}

QString formatParamValue(const QString& value) {
    if (isRfc9110Token(value)) {
        return value;
    }
    QString out;
    out.reserve(value.size() + 2);
    out.append(u'"');
    for (QChar ch : value) {
        if (ch == u'"' || ch == u'\\') {
            out.append(u'\\');
        }
        out.append(ch);
    }
    out.append(u'"');
    return out;
}

QString formatScale(double scale) {
    if (!std::isfinite(scale) || scale <= 0.0) {
        return QStringLiteral("1");
    }
    QString formatted = QString::number(scale, 'f', 4);
    while (formatted.contains(u'.') && formatted.endsWith(u'0')) {
        formatted.chop(1);
    }
    if (formatted.endsWith(u'.')) {
        formatted.chop(1);
    }
    return formatted;
}

QStringList splitRespectingQuotes(QStringView input, QChar separator) {
    QStringList parts;
    QString current;
    bool inQuotes = false;
    bool escaped = false;

    for (QChar ch : input) {
        if (escaped) {
            current.append(ch);
            escaped = false;
            continue;
        }
        if (inQuotes) {
            if (ch == u'\\') {
                current.append(ch);
                escaped = true;
            } else if (ch == u'"') {
                current.append(ch);
                inQuotes = false;
            } else {
                current.append(ch);
            }
        } else {
            if (ch == u'"') {
                current.append(ch);
                inQuotes = true;
            } else if (ch == separator) {
                parts.append(current);
                current.clear();
            } else {
                current.append(ch);
            }
        }
    }
    if (!current.isEmpty() || !parts.isEmpty()) {
        parts.append(current);
    }
    return parts;
}

std::optional<QString> parseParamValue(QStringView raw) {
    const QStringView trimmed = raw.trimmed();
    if (trimmed.isEmpty()) {
        return QString{};
    }
    if (trimmed.front() == u'"') {
        if (trimmed.size() < 2 || trimmed.back() != u'"') {
            return std::nullopt;
        }
        QString out;
        out.reserve(trimmed.size() - 2);
        bool escaped = false;
        for (qsizetype i = 1; i < trimmed.size() - 1; ++i) {
            const QChar ch = trimmed[i];
            if (escaped) {
                out.append(ch);
                escaped = false;
            } else if (ch == u'\\') {
                escaped = true;
            } else if (ch == u'"') {
                return std::nullopt;
            } else {
                out.append(ch);
            }
        }
        if (escaped) {
            return std::nullopt;
        }
        return out;
    }
    return trimmed.toString();
}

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
    const QString activeDialect = dialect.isEmpty() ? QString(kDialectName) : dialect;
    QStringList parts;
    parts.reserve(12);
    parts.append(QStringLiteral("text/%1+vml").arg(activeDialect));
    parts.append(QStringLiteral("target=%1").arg(formatParamValue(toWireString(target))));
    parts.append(QStringLiteral("compositor=%1").arg(formatParamValue(compositor)));
    parts.append(QStringLiteral("color-scheme=%1").arg(formatParamValue(toWireString(colorScheme))));
    parts.append(QStringLiteral("theme=%1").arg(formatParamValue(toWireString(theme))));
    parts.append(QStringLiteral("tiling=%1").arg(tiling ? QStringLiteral("true") : QStringLiteral("false")));
    parts.append(QStringLiteral("scale=%1").arg(formatScale(scale)));
    parts.append(QStringLiteral("width=%1").arg(width));
    parts.append(QStringLiteral("height=%1").arg(height));
    parts.append(QStringLiteral("reduced-motion=%1").arg(reducedMotion ? QStringLiteral("true") : QStringLiteral("false")));
    parts.append(QStringLiteral("locale=%1").arg(formatParamValue(locale)));
    parts.append(QStringLiteral("os=%1").arg(formatParamValue(osVersion)));
    return parts.join(QStringLiteral("; "));
}

std::optional<ClientProfile> ClientProfile::parseAcceptHeader(QStringView header) {
    const QStringView trimmedHeader = header.trimmed();
    if (trimmedHeader.isEmpty()) {
        return std::nullopt;
    }

    struct Candidate {
        ClientProfile profile;
        double quality = 1.0;
        bool isPrimaryMediaType = false;
    };

    std::optional<Candidate> best;
    const QStringList ranges = splitRespectingQuotes(trimmedHeader, u',');

    for (const QString& range : ranges) {
        const QString trimmedRange = range.trimmed();
        if (trimmedRange.isEmpty()) {
            continue;
        }
        const QStringList segments = splitRespectingQuotes(trimmedRange, u';');
        if (segments.isEmpty()) {
            continue;
        }
        const QString mediaType = segments.first().trimmed().toLower();
        const bool isPrimary = (mediaType == kVmlMediaType);
        const bool isLegacy = (mediaType == kLegacyVmlMediaType);
        if (!isPrimary && !isLegacy) {
            continue;
        }

        ClientProfile profile;
        profile.dialect = QString(kDialectName);
        double quality = 1.0;
        bool valid = true;

        for (qsizetype i = 1; i < segments.size(); ++i) {
            const QString seg = segments[i].trimmed();
            if (seg.isEmpty()) {
                continue;
            }
            const qsizetype eqPos = seg.indexOf(u'=');
            if (eqPos <= 0) {
                valid = false;
                break;
            }
            const QString key = seg.left(eqPos).trimmed().toLower();
            const auto parsedVal = parseParamValue(QStringView(seg).mid(eqPos + 1));
            if (!parsedVal.has_value()) {
                valid = false;
                break;
            }
            const QString& val = *parsedVal;

            if (key == QLatin1StringView("q")) {
                bool ok = false;
                const double q = val.toDouble(&ok);
                if (!ok || !std::isfinite(q) || q < 0.0 || q > 1.0) {
                    valid = false;
                    break;
                }
                quality = q;
            } else if (key == QLatin1StringView("target")) {
                const auto parsedTarget = targetPlatformFromString(val);
                if (!parsedTarget.has_value()) {
                    valid = false;
                    break;
                }
                profile.target = *parsedTarget;
            } else if (key == QLatin1StringView("compositor")) {
                profile.compositor = val;
            } else if (key == QLatin1StringView("color-scheme")) {
                const auto parsedScheme = colorSchemeFromString(val);
                if (!parsedScheme.has_value()) {
                    valid = false;
                    break;
                }
                profile.colorScheme = *parsedScheme;
            } else if (key == QLatin1StringView("theme")) {
                const auto parsedTheme = omarchyThemeFromString(val);
                if (!parsedTheme.has_value()) {
                    valid = false;
                    break;
                }
                profile.theme = *parsedTheme;
            } else if (key == QLatin1StringView("tiling")) {
                const auto parsedBool = parseBool(val);
                if (!parsedBool.has_value()) {
                    valid = false;
                    break;
                }
                profile.tiling = *parsedBool;
            } else if (key == QLatin1StringView("scale")) {
                bool ok = false;
                const double s = val.toDouble(&ok);
                if (!ok || !std::isfinite(s) || s <= 0.0) {
                    valid = false;
                    break;
                }
                profile.scale = s;
            } else if (key == QLatin1StringView("width")) {
                bool ok = false;
                const int w = val.toInt(&ok);
                if (!ok || w <= 0) {
                    valid = false;
                    break;
                }
                profile.width = w;
            } else if (key == QLatin1StringView("height")) {
                bool ok = false;
                const int h = val.toInt(&ok);
                if (!ok || h <= 0) {
                    valid = false;
                    break;
                }
                profile.height = h;
            } else if (key == QLatin1StringView("reduced-motion")) {
                const auto parsedBool = parseBool(val);
                if (!parsedBool.has_value()) {
                    valid = false;
                    break;
                }
                profile.reducedMotion = *parsedBool;
            } else if (key == QLatin1StringView("locale")) {
                profile.locale = val;
            } else if (key == QLatin1StringView("os")) {
                profile.osVersion = val;
            }
        }

        if (!valid || quality <= 0.0) {
            continue;
        }

        if (!best.has_value()
            || quality > best->quality
            || (quality == best->quality && isPrimary && !best->isPrimaryMediaType)) {
            best = Candidate{std::move(profile), quality, isPrimary};
        }
    }

    if (!best.has_value()) {
        return std::nullopt;
    }
    return best->profile;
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
    p.locale = QLocale::system().bcp47Name();
    if (p.locale.isEmpty()) {
        p.locale = QStringLiteral("en-US");
    }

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
