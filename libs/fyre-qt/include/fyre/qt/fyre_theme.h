#pragma once

#include "fyre/bridge/profile.h"

#include <QString>
#include <QVariantList>
#include <QVariantMap>
#include <QVector>

namespace fyre::qt {

struct OmarchyPalette {
    fyre::bridge::OmarchyTheme theme = fyre::bridge::OmarchyTheme::TokyoNight;
    QString id;
    QString name;
    bool isDark = true;

    QString windowBg;
    QString sidebarBg;
    QString surfaceBg;
    QString surfaceElevated;
    QString surfaceInput;
    QString border;
    QString borderFocus;
    QString textPrimary;
    QString textSecondary;
    QString textMuted;
    QString accent;
    QString accentHover;
    QString accentText;
    QString accentSoft;
    QString success;
    QString warning;
    QString danger;
    QString info;

    [[nodiscard]] QVariantMap toVariantMap() const;
};

[[nodiscard]] OmarchyPalette paletteForTheme(fyre::bridge::OmarchyTheme theme);
[[nodiscard]] QVector<OmarchyPalette> allOmarchyPalettes();
[[nodiscard]] QVariantList allOmarchyPalettesVariant();

} // namespace fyre::qt
