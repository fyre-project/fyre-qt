#pragma once

#include "fyre/bridge/profile.h"

#include <QString>

namespace fyre::showcase {

struct ShowcaseDocuments {
    [[nodiscard]] static QString tokensVss();
    [[nodiscard]] static QString qtVss();

    [[nodiscard]] static QString vmlForRoute(
        QStringView path,
        const fyre::bridge::ClientProfile& profile,
        int navHistoryDepth = 1);
};

} // namespace fyre::showcase
