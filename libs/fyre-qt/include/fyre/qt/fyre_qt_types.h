#pragma once

#include <fyre/bridge/bridge.hpp>

#include <QByteArray>
#include <QString>
#include <QVariantMap>

#include <optional>
#include <string>
#include <string_view>

namespace fyre::qt {

enum class TargetPlatform {
    LinuxWayland,
    LinuxX11,
    MacOS,
    Windows,
    Unknown,
};

enum class OmarchyTheme {
    TokyoNight,
    Catppuccin,
    Nord,
    Gruvbox,
    Everforest,
    SystemLight,
};

enum class DiagnosticSeverity {
    Info,
    Warning,
    Error,
};

enum class MemoryPressureLevel : uint8_t {
    Warning = 0,
    Critical = 1,
};

struct Diagnostic {
    DiagnosticSeverity severity = DiagnosticSeverity::Warning;
    QString code;
    QString message;
    std::optional<fyre::bridge::NodeId> nodeId;
};

[[nodiscard]] inline QString toQString(std::string_view sv) {
    return QString::fromUtf8(sv.data(), static_cast<qsizetype>(sv.size()));
}

[[nodiscard]] inline std::string toStdString(const QString& s) {
    const QByteArray utf8 = s.toUtf8();
    return std::string(utf8.constData(), static_cast<size_t>(utf8.size()));
}

// Lossless 64-bit unsigned decimal serialization for C++ <-> QML boundary
// (avoids JS IEEE-754 double precision loss above 2^53).
[[nodiscard]] inline QString nodeIdToString(fyre::bridge::NodeId id) {
    return QString::number(static_cast<qulonglong>(id));
}

[[nodiscard]] inline fyre::bridge::NodeId parseNodeIdString(const QString& text, bool* ok = nullptr) {
    const QString trimmed = text.trimmed();
    if (trimmed.isEmpty()) {
        if (ok) {
            *ok = false;
        }
        return fyre::bridge::kInvalidNodeId;
    }
    for (const QChar ch : trimmed) {
        if (!ch.isDigit()) {
            if (ok) {
                *ok = false;
            }
            return fyre::bridge::kInvalidNodeId;
        }
    }
    bool parsed = false;
    const qulonglong val = trimmed.toULongLong(&parsed, 10);
    if (ok) {
        *ok = parsed;
    }
    return parsed ? static_cast<fyre::bridge::NodeId>(val) : fyre::bridge::kInvalidNodeId;
}

[[nodiscard]] inline QString tabIdToString(fyre::bridge::TabId id) {
    return QString::number(static_cast<qulonglong>(id));
}

[[nodiscard]] inline fyre::bridge::TabId parseTabIdString(const QString& text, bool* ok = nullptr) {
    return static_cast<fyre::bridge::TabId>(parseNodeIdString(text, ok));
}

[[nodiscard]] inline QString toWireString(DiagnosticSeverity severity) {
    switch (severity) {
    case DiagnosticSeverity::Info:
        return QStringLiteral("info");
    case DiagnosticSeverity::Warning:
        return QStringLiteral("warning");
    case DiagnosticSeverity::Error:
        return QStringLiteral("error");
    }
    return QStringLiteral("warning");
}

[[nodiscard]] inline QString toWireString(TargetPlatform platform) {
    switch (platform) {
    case TargetPlatform::LinuxWayland:
        return QStringLiteral("linux-wayland");
    case TargetPlatform::LinuxX11:
        return QStringLiteral("linux-x11");
    case TargetPlatform::MacOS:
        return QStringLiteral("macos");
    case TargetPlatform::Windows:
        return QStringLiteral("windows");
    case TargetPlatform::Unknown:
        return QStringLiteral("unknown");
    }
    return QStringLiteral("unknown");
}

[[nodiscard]] inline QString toWireString(OmarchyTheme theme) {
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

[[nodiscard]] inline OmarchyTheme omarchyThemeFromString(const QString& name) {
    const QString key = name.trimmed().toLower();
    if (key == QStringLiteral("catppuccin")) {
        return OmarchyTheme::Catppuccin;
    }
    if (key == QStringLiteral("nord")) {
        return OmarchyTheme::Nord;
    }
    if (key == QStringLiteral("gruvbox")) {
        return OmarchyTheme::Gruvbox;
    }
    if (key == QStringLiteral("everforest")) {
        return OmarchyTheme::Everforest;
    }
    if (key == QStringLiteral("system-light") || key == QStringLiteral("light")) {
        return OmarchyTheme::SystemLight;
    }
    return OmarchyTheme::TokyoNight;
}

struct QtClientProfile {
    QString dialect = QStringLiteral("qt");
    QString mediaType = QStringLiteral("text/qt+vml");
    QString specVersion = QStringLiteral("1.2");
    QString vmlVersion = QStringLiteral("2.1");
    QString vssVersion = QStringLiteral("1.1");
    QString qtVersion;
    TargetPlatform platform = TargetPlatform::Unknown;
    QString desktopEnvironment = QStringLiteral("generic");
    QString target = QStringLiteral("omarchy");
    QString compositor = QStringLiteral("hyprland");
    QString osVersion = QStringLiteral("omarchy-4");
    bool tiling = true;
    OmarchyTheme omarchyTheme = OmarchyTheme::TokyoNight;
    QString colorScheme = QStringLiteral("dark"); // Concrete "light" or "dark"
    double scaleFactor = 1.0;
    int viewportWidth = 1280;
    int viewportHeight = 800;
    bool reducedMotion = false;
    bool highContrast = false;

    [[nodiscard]] fyre::bridge::ClientProfile toBridgeProfile() const {
        fyre::bridge::ClientProfile p;
        p.dialect = toStdString(dialect);
        p.mediaType = toStdString(mediaType);
        const QString concreteScheme =
            (colorScheme.trimmed().toLower() == QStringLiteral("light"))
                ? QStringLiteral("light")
                : QStringLiteral("dark");
        p.params = {
            {"version", toStdString(vmlVersion)},
            {"vss", toStdString(vssVersion)},
            {"spec", toStdString(specVersion)},
            {"platform", toStdString(toWireString(platform))},
            {"desktop", toStdString(desktopEnvironment)},
            {"target", toStdString(target)},
            {"compositor", toStdString(compositor)},
            {"tiling", tiling ? "true" : "false"},
            {"theme", toStdString(toWireString(omarchyTheme))},
            {"color-scheme", toStdString(concreteScheme)},
            {"scale", std::to_string(scaleFactor)},
            {"viewport", std::to_string(viewportWidth) + "x" + std::to_string(viewportHeight)},
            {"reduced-motion", reducedMotion ? "true" : "false"},
            {"high-contrast", highContrast ? "true" : "false"},
        };
        if (!osVersion.isEmpty()) {
            p.params.push_back({"os", toStdString(osVersion)});
        }
        if (!qtVersion.isEmpty()) {
            p.params.push_back({"qt", toStdString(qtVersion)});
        }
        return p;
    }

    [[nodiscard]] QString toAcceptHeader() const {
        const auto formatted = fyre::bridge::formatAcceptHeader(toBridgeProfile());
        return formatted.has_value() ? toQString(*formatted) : mediaType;
    }

    [[nodiscard]] QVariantMap toVariantMap() const {
        return QVariantMap{
            {QStringLiteral("dialect"), dialect},
            {QStringLiteral("mediaType"), mediaType},
            {QStringLiteral("specVersion"), specVersion},
            {QStringLiteral("vmlVersion"), vmlVersion},
            {QStringLiteral("vssVersion"), vssVersion},
            {QStringLiteral("qtVersion"), qtVersion},
            {QStringLiteral("platform"), toWireString(platform)},
            {QStringLiteral("desktopEnvironment"), desktopEnvironment},
            {QStringLiteral("target"), target},
            {QStringLiteral("compositor"), compositor},
            {QStringLiteral("osVersion"), osVersion},
            {QStringLiteral("tiling"), tiling},
            {QStringLiteral("omarchyTheme"), toWireString(omarchyTheme)},
            {QStringLiteral("colorScheme"), colorScheme},
            {QStringLiteral("scaleFactor"), scaleFactor},
            {QStringLiteral("viewportWidth"), viewportWidth},
            {QStringLiteral("viewportHeight"), viewportHeight},
            {QStringLiteral("reducedMotion"), reducedMotion},
            {QStringLiteral("highContrast"), highContrast},
            {QStringLiteral("acceptHeader"), toAcceptHeader()},
        };
    }
};

} // namespace fyre::qt
