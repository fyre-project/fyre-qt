#include "fyre/qt/fyre_theme.h"

namespace fyre::qt {

using fyre::bridge::OmarchyTheme;

QVariantMap OmarchyPalette::toVariantMap() const {
    return QVariantMap{
        {QStringLiteral("id"), id},
        {QStringLiteral("name"), name},
        {QStringLiteral("isDark"), isDark},
        {QStringLiteral("windowBg"), windowBg},
        {QStringLiteral("sidebarBg"), sidebarBg},
        {QStringLiteral("surfaceBg"), surfaceBg},
        {QStringLiteral("surfaceElevated"), surfaceElevated},
        {QStringLiteral("surfaceInput"), surfaceInput},
        {QStringLiteral("border"), border},
        {QStringLiteral("borderFocus"), borderFocus},
        {QStringLiteral("textPrimary"), textPrimary},
        {QStringLiteral("textSecondary"), textSecondary},
        {QStringLiteral("textMuted"), textMuted},
        {QStringLiteral("accent"), accent},
        {QStringLiteral("accentHover"), accentHover},
        {QStringLiteral("accentText"), accentText},
        {QStringLiteral("accentSoft"), accentSoft},
        {QStringLiteral("success"), success},
        {QStringLiteral("warning"), warning},
        {QStringLiteral("danger"), danger},
        {QStringLiteral("info"), info},
    };
}

OmarchyPalette paletteForTheme(OmarchyTheme theme) {
    switch (theme) {
    case OmarchyTheme::TokyoNight:
        return OmarchyPalette{
            OmarchyTheme::TokyoNight,
            QStringLiteral("tokyo-night"),
            QStringLiteral("Tokyo Night"),
            true,
            QStringLiteral("#1a1b26"),
            QStringLiteral("#14151e"),
            QStringLiteral("#1f2335"),
            QStringLiteral("#24283b"),
            QStringLiteral("#16161e"),
            QStringLiteral("#2f3549"),
            QStringLiteral("#7aa2f7"),
            QStringLiteral("#c0caf5"),
            QStringLiteral("#a9b4db"),
            QStringLiteral("#8c97be"),
            QStringLiteral("#7aa2f7"),
            QStringLiteral("#89b4fa"),
            QStringLiteral("#131520"),
            QStringLiteral("#222b49"),
            QStringLiteral("#9ece6a"),
            QStringLiteral("#e0af68"),
            QStringLiteral("#f7768e"),
            QStringLiteral("#7dcfff"),
        };
    case OmarchyTheme::Catppuccin:
        return OmarchyPalette{
            OmarchyTheme::Catppuccin,
            QStringLiteral("catppuccin"),
            QStringLiteral("Catppuccin"),
            true,
            QStringLiteral("#1e1e2e"),
            QStringLiteral("#181825"),
            QStringLiteral("#242437"),
            QStringLiteral("#313244"),
            QStringLiteral("#11111b"),
            QStringLiteral("#45475a"),
            QStringLiteral("#cba6f7"),
            QStringLiteral("#cdd6f4"),
            QStringLiteral("#bac2de"),
            QStringLiteral("#9ca2bc"),
            QStringLiteral("#cba6f7"),
            QStringLiteral("#d5b8fa"),
            QStringLiteral("#11111b"),
            QStringLiteral("#2e2444"),
            QStringLiteral("#a6e3a1"),
            QStringLiteral("#f9e2af"),
            QStringLiteral("#f38ba8"),
            QStringLiteral("#89dceb"),
        };
    case OmarchyTheme::Nord:
        return OmarchyPalette{
            OmarchyTheme::Nord,
            QStringLiteral("nord"),
            QStringLiteral("Nord"),
            true,
            QStringLiteral("#2e3440"),
            QStringLiteral("#252a34"),
            QStringLiteral("#3b4252"),
            QStringLiteral("#434c5e"),
            QStringLiteral("#242933"),
            QStringLiteral("#4c566a"),
            QStringLiteral("#88c0d0"),
            QStringLiteral("#eceff4"),
            QStringLiteral("#d8dee9"),
            QStringLiteral("#b2c0d8"),
            QStringLiteral("#88c0d0"),
            QStringLiteral("#8fbcbb"),
            QStringLiteral("#20252e"),
            QStringLiteral("#314452"),
            QStringLiteral("#a3be8c"),
            QStringLiteral("#ebcb8b"),
            QStringLiteral("#bf616a"),
            QStringLiteral("#81a1c1"),
        };
    case OmarchyTheme::Gruvbox:
        return OmarchyPalette{
            OmarchyTheme::Gruvbox,
            QStringLiteral("gruvbox"),
            QStringLiteral("Gruvbox"),
            true,
            QStringLiteral("#1d2021"),
            QStringLiteral("#17191a"),
            QStringLiteral("#282828"),
            QStringLiteral("#32302f"),
            QStringLiteral("#141617"),
            QStringLiteral("#433e3b"),
            QStringLiteral("#fe8019"),
            QStringLiteral("#ebdbb2"),
            QStringLiteral("#d5c4a1"),
            QStringLiteral("#a89984"),
            QStringLiteral("#fe8019"),
            QStringLiteral("#fabd2f"),
            QStringLiteral("#1d2021"),
            QStringLiteral("#3b2a1d"),
            QStringLiteral("#b8bb26"),
            QStringLiteral("#fabd2f"),
            QStringLiteral("#fb4934"),
            QStringLiteral("#83a598"),
        };
    case OmarchyTheme::Everforest:
        return OmarchyPalette{
            OmarchyTheme::Everforest,
            QStringLiteral("everforest"),
            QStringLiteral("Everforest"),
            true,
            QStringLiteral("#272e33"),
            QStringLiteral("#1f2529"),
            QStringLiteral("#2e383c"),
            QStringLiteral("#374145"),
            QStringLiteral("#1e2326"),
            QStringLiteral("#475258"),
            QStringLiteral("#a7c080"),
            QStringLiteral("#d3c6aa"),
            QStringLiteral("#b9b09a"),
            QStringLiteral("#a3b0a6"),
            QStringLiteral("#a7c080"),
            QStringLiteral("#83c092"),
            QStringLiteral("#1e2326"),
            QStringLiteral("#303d31"),
            QStringLiteral("#a7c080"),
            QStringLiteral("#dbbc7f"),
            QStringLiteral("#e67e80"),
            QStringLiteral("#7fbbb3"),
        };
    case OmarchyTheme::SystemLight:
        return OmarchyPalette{
            OmarchyTheme::SystemLight,
            QStringLiteral("system-light"),
            QStringLiteral("System Light"),
            false,
            QStringLiteral("#f3f5fa"),
            QStringLiteral("#e7ecf5"),
            QStringLiteral("#ffffff"),
            QStringLiteral("#f8f9fc"),
            QStringLiteral("#eef2f8"),
            QStringLiteral("#d4dce8"),
            QStringLiteral("#3b6cf5"),
            QStringLiteral("#182032"),
            QStringLiteral("#46526a"),
            QStringLiteral("#525e75"),
            QStringLiteral("#3b6cf5"),
            QStringLiteral("#2957db"),
            QStringLiteral("#ffffff"),
            QStringLiteral("#e5eeff"),
            QStringLiteral("#1c8c50"),
            QStringLiteral("#b86e14"),
            QStringLiteral("#d63653"),
            QStringLiteral("#0f80a8"),
        };
    }

    return paletteForTheme(OmarchyTheme::TokyoNight);
}

QVector<OmarchyPalette> allOmarchyPalettes() {
    return {
        paletteForTheme(OmarchyTheme::TokyoNight),
        paletteForTheme(OmarchyTheme::Catppuccin),
        paletteForTheme(OmarchyTheme::Nord),
        paletteForTheme(OmarchyTheme::Gruvbox),
        paletteForTheme(OmarchyTheme::Everforest),
        paletteForTheme(OmarchyTheme::SystemLight),
    };
}

QVariantList allOmarchyPalettesVariant() {
    QVariantList out;
    const auto palettes = allOmarchyPalettes();
    out.reserve(palettes.size());
    for (const auto& p : palettes) {
        out.append(p.toVariantMap());
    }
    return out;
}

} // namespace fyre::qt
