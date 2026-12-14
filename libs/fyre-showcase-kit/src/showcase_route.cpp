#include "fyre/showcase/showcase_route.h"

namespace fyre::showcase {

QVariantMap ShowcaseRoute::toVariantMap() const {
    return QVariantMap{
        {QStringLiteral("path"), path},
        {QStringLiteral("title"), title},
        {QStringLiteral("subtitle"), subtitle},
        {QStringLiteral("section"), section},
        {QStringLiteral("icon"), icon},
    };
}

const QVector<ShowcaseRoute>& allShowcaseRoutes() {
    static const QVector<ShowcaseRoute> kRoutes = {
        {
            QStringLiteral("/counter"),
            QStringLiteral("Counter"),
            QStringLiteral("Atomic RenderCommit diffs & live KPI counter"),
            QStringLiteral("CORE"),
            QStringLiteral("bolt"),
        },
        {
            QStringLiteral("/desktop-native"),
            QStringLiteral("Desktop & Omarchy"),
            QStringLiteral("Accept negotiation, Hyprland & platform target switcher"),
            QStringLiteral("CORE"),
            QStringLiteral("desktop"),
        },
        {
            QStringLiteral("/vss"),
            QStringLiteral("View Style Sheets"),
            QStringLiteral("VSS 1.1 Core: @import, @layer, @media, @supports, &, var(), attr(), reset"),
            QStringLiteral("CORE"),
            QStringLiteral("palette"),
        },
        {
            QStringLiteral("/typography"),
            QStringLiteral("Typography & Fonts"),
            QStringLiteral("Font hierarchy, Markdown, formatters & live FontFace registry"),
            QStringLiteral("CONTROLS"),
            QStringLiteral("font"),
        },
        {
            QStringLiteral("/controls"),
            QStringLiteral("Controls & Dialogs"),
            QStringLiteral("Qt Quick Controls 2 buttons, chips & Alert/Confirm/Prompt dialogs"),
            QStringLiteral("CONTROLS"),
            QStringLiteral("sliders"),
        },
        {
            QStringLiteral("/forms"),
            QStringLiteral("Forms"),
            QStringLiteral("Unidirectional EditControl for TextField, Switch, CheckBox, Radio & Slider"),
            QStringLiteral("CONTROLS"),
            QStringLiteral("terminal"),
        },
        {
            QStringLiteral("/indicators"),
            QStringLiteral("Indicators"),
            QStringLiteral("ProgressBar, BusyIndicator, status badges & step controls"),
            QStringLiteral("CONTROLS"),
            QStringLiteral("gauge"),
        },
        {
            QStringLiteral("/layout"),
            QStringLiteral("Layout"),
            QStringLiteral("ColumnLayout, RowLayout, GridLayout, Flow & Surface cards"),
            QStringLiteral("LAYOUT & DATA"),
            QStringLiteral("layers"),
        },
        {
            QStringLiteral("/collections"),
            QStringLiteral("Collections"),
            QStringLiteral("Scrollable lists, TabBar segments & filterable catalog"),
            QStringLiteral("LAYOUT & DATA"),
            QStringLiteral("folder"),
        },
        {
            QStringLiteral("/animations"),
            QStringLiteral("Animations"),
            QStringLiteral("120fps SpringAnimation race, PhaseAnimator & AnimatedVisibility"),
            QStringLiteral("MOTION & MEDIA"),
            QStringLiteral("play"),
        },
        {
            QStringLiteral("/media"),
            QStringLiteral("Media"),
            QStringLiteral("Offline procedural PNG images, 404 fallback slot & icons"),
            QStringLiteral("MOTION & MEDIA"),
            QStringLiteral("image"),
        },
        {
            QStringLiteral("/navigation"),
            QStringLiteral("Navigation"),
            QStringLiteral("History stack (Detail #1 -> #2 -> Pop to Root) & Modal Popup"),
            QStringLiteral("MOTION & MEDIA"),
            QStringLiteral("compass"),
        },
        {
            QStringLiteral("/graphics"),
            QStringLiteral("Graphics & Controls"),
            QStringLiteral("Vector shapes, trim/stroke, ZStack, Gauge, AsyncImage & SwiftUI-parity controls"),
            QStringLiteral("MOTION & MEDIA"),
            QStringLiteral("shapes"),
        },
        {
            QStringLiteral("/lifecycle"),
            QStringLiteral("Lifecycle & Offline"),
            QStringLiteral("VML <head> 4-tier lifecycle templates, PWA cache & HTTP 503 retry"),
            QStringLiteral("RESILIENCE"),
            QStringLiteral("offline"),
        },
        {
            QStringLiteral("/resiliency"),
            QStringLiteral("Resiliency Lab"),
            QStringLiteral("Live fault injection for bad tags, casing typos & broken modifiers"),
            QStringLiteral("RESILIENCE"),
            QStringLiteral("shield"),
        },
        {
            QStringLiteral("/benchmark"),
            QStringLiteral("Benchmark"),
            QStringLiteral("200-op live RenderCommit burst with p50 / p95 telemetry"),
            QStringLiteral("RESILIENCE"),
            QStringLiteral("sparkle"),
        },
    };
    return kRoutes;
}

QVariantList allShowcaseRoutesVariant() {
    QVariantList out;
    const auto& routes = allShowcaseRoutes();
    out.reserve(routes.size());
    for (const auto& r : routes) {
        out.append(r.toVariantMap());
    }
    return out;
}

std::optional<ShowcaseRoute> findShowcaseRoute(QStringView path) {
    for (const auto& r : allShowcaseRoutes()) {
        if (r.path == path) {
            return r;
        }
    }
    if (path.startsWith(u"/navigation/")) {
        return findShowcaseRoute(u"/navigation");
    }
    if (path.startsWith(u"/lifecycle/")) {
        return findShowcaseRoute(u"/lifecycle");
    }
    return std::nullopt;
}

} // namespace fyre::showcase
