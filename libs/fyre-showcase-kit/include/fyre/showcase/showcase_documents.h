#pragma once

#include "fyre/qt/fyre_qt_types.h"

#include <QString>

namespace fyre::showcase {

struct ShowcaseDocuments {
    [[nodiscard]] static QString tokensVss();
    [[nodiscard]] static QString qtVss();

    [[nodiscard]] static QString vmlForRoute(
        QStringView path,
        const fyre::qt::QtClientProfile& profile,
        int navHistoryDepth = 1);
};

} // namespace fyre::showcase
