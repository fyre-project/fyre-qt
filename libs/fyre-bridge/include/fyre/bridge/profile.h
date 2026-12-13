#pragma once

#include <QString>
#include <QStringView>

#include <optional>

namespace fyre::bridge {

enum class TargetPlatform {
    Omarchy,
    Kde,
    Gnome,
    Wayland,
    MacOS,
    Windows,
    Embedded,
};

[[nodiscard]] QString toWireString(TargetPlatform platform);
[[nodiscard]] std::optional<TargetPlatform> targetPlatformFromString(QStringView value);

enum class ColorScheme {
    Dark,
    Light,
};

[[nodiscard]] QString toWireString(ColorScheme scheme);
[[nodiscard]] std::optional<ColorScheme> colorSchemeFromString(QStringView value);

enum class OmarchyTheme {
    TokyoNight,
    Catppuccin,
    Nord,
    Gruvbox,
    Everforest,
    SystemLight,
};

[[nodiscard]] QString toWireString(OmarchyTheme theme);
[[nodiscard]] std::optional<OmarchyTheme> omarchyThemeFromString(QStringView value);

struct ClientProfile {
    QString dialect = QStringLiteral("qt");
    TargetPlatform target = TargetPlatform::Omarchy;
    QString compositor = QStringLiteral("hyprland");
    ColorScheme colorScheme = ColorScheme::Dark;
    OmarchyTheme theme = OmarchyTheme::TokyoNight;
    bool tiling = true;
    double scale = 1.0;
    int width = 1280;
    int height = 800;
    bool reducedMotion = false;
    QString locale = QStringLiteral("en-US");
    QString osVersion = QStringLiteral("omarchy-4");

    // Extended Accept parameters (Fyre parity)
    QString input = QStringLiteral("mouse");
    QString orientation = QStringLiteral("landscape");
    QString contrast = QStringLiteral("normal");
    QString dir = QStringLiteral("ltr");
    QString tz = QStringLiteral("UTC");
    QString calendar = QStringLiteral("gregorian");
    QString measure = QStringLiteral("metric");
    QString hourCycle = QStringLiteral("h23");

    [[nodiscard]] QString acceptHeader() const;
    [[nodiscard]] static std::optional<ClientProfile> parseAcceptHeader(QStringView header);

    [[nodiscard]] static ClientProfile omarchyDefault();
    [[nodiscard]] static ClientProfile kdeDefault();
    [[nodiscard]] static ClientProfile macosDefault();
    [[nodiscard]] static ClientProfile windowsDefault();
    [[nodiscard]] static ClientProfile detectCurrentHost();

    [[nodiscard]] bool operator==(const ClientProfile& other) const = default;
};

} // namespace fyre::bridge
