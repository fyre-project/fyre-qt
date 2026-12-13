<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="https://raw.githubusercontent.com/fyre-project/fyre-brand/main/svg/fyre-lockup-dark.svg" />
    <source media="(prefers-color-scheme: light)" srcset="https://raw.githubusercontent.com/fyre-project/fyre-brand/main/svg/fyre-lockup-light.svg" />
    <img alt="fyre" src="https://raw.githubusercontent.com/fyre-project/fyre-brand/main/svg/fyre-lockup-dark.svg" height="64" />
  </picture>
</p>

# Fyre Qt

Native **Qt 6 / Qt Quick (QML)** client and interactive 15-screen showcase for **Fyre** (`text/qt+vml` & `text/qt+vss`), crafted out of the box for **Omarchy 4 (Hyprland + Quickshell)**, **KDE Plasma 6**, **GNOME / Wayland**, **macOS**, **Windows**, and **Qt Embedded**.

---

## Highlights

- **Strict `qt` dialect normalization**: `<!doctype qt+vml>`, `text/qt+vml`, `text/qt+vss`, and `dialect = "qt"`.
- **Native Qt Quick Scene Graph — Zero WebViews**: 30+ authentic Qt Quick & Qt Quick Controls 2 elements (`ColumnLayout`, `RowLayout`, `GridLayout`, `Flow`, `ScrollView`, `Card`, `Text`, `Markdown`, `Button`/`TonalButton`/`OutlinedButton`, `TextField`, `Switch`, `CheckBox`, `RadioButton`, `Slider`, `SpinBox`, `TabBar`, `ProgressBar`, `BusyIndicator`, `Image`, `AnimatedBox`, `PhaseAnimator`, `AnimatedCounter`, `AnimatedVisibility`, `Modal`, `Dialog`, `LifecycleOverlay`).
- **Omarchy 4 First-Class Experience**: Tokyo Night default dark chrome plus instant live theme switching (`Tokyo Night`, `Catppuccin`, `Nord`, `Gruvbox`, `Everforest`, `System Light`) that updates both the desktop shell and live `ClientProfile` (`@media (color-scheme: ...)` & `@media (theme: ...)`).
- **Full VSS 1.0 Core Engine**: `@import`, `@layer`, `@media`, `@supports`, `&` selector nesting, `--custom-properties`, `var()`, `attr()`, `reset;`, and interned style tables.
- **Preserved QML Item Identity**: Incremental child syncing keyed by `NodeId` keeps `TextField` focus intact while typing and runs real 120fps `SpringAnimation` / `NumberAnimation` `Behavior` transitions across atomic `RenderCommit` mutations.
- **Zero Warnings**: Compiles cleanly in C++20 under `-Wall -Wextra -Wpedantic` with **0 compiler warnings** and **0 QML runtime warnings**.

---

## Architecture

```
fyre-qt/
├── libs/
│   ├── fyre-bridge/         # C++20 VML parser, VSS 1.0 engine, ClientProfile Accept header,
│   │                        # 4-tier LifecycleTemplateStore & LocalVmlMockHost
│   ├── fyre-qt/             # Native Qt Quick renderer: FyreStore, FyreQtStyleParser,
│   │                        # FyreFontRegistry, FyreProceduralImageProvider, FyreEngine,
│   │                        # FyreTabSession & embedded QML module (Fyre.Qt)
│   └── fyre-showcase-kit/   # 15 curated VML/VSS showcase routes & ShowcaseController
├── app/                     # Omarchy 4 / Hyprland Qt Quick desktop shell (FyreQtShowcase)
└── scripts/run-showcase.sh  # Convenience build / test / run / screenshot launcher
```

### Media Types & Content Negotiation

Fyre Qt negotiates capabilities and live desktop environment context via HTTP `Accept`:

```http
Accept: text/qt+vml; target=omarchy; compositor=hyprland; color-scheme=dark; theme=tokyo-night; tiling=true; scale=1; width=1280; height=800
```

| Asset | Media Type | Doctype / Syntax |
| :--- | :--- | :--- |
| View Markup (VML) | `text/qt+vml` | `<!doctype qt+vml>` |
| View Style Sheets (VSS) | `text/qt+vss` | Qt Quick modifiers (`.padding(16).radius(12)` or `padding(16); radius(12);`) |

---

## 15-Screen Showcase Catalog

| # | Route | Screen | Highlights |
| :-: | :--- | :--- | :--- |
| 1 | `/counter` | **Counter** | Atomic `SetText` / `SetAttribute` diffs & `AnimatedCounter` |
| 2 | `/desktop-native` | **Desktop & Omarchy** | Live `Accept` header & target switcher (`Omarchy 4`, `KDE Plasma 6`, `GNOME`, `Wayland`, `macOS`, `Windows`, `Embedded`) |
| 3 | `/vss` | **View Style Sheets** | External `/styles/qt.vss` + `@import /styles/tokens.vss` + inline `<style>`, `@layer`, `@media`, `@supports`, `&` nesting, `var()`, `attr()`, `reset;` |
| 4 | `/typography` | **Typography & Fonts** | `Text.MarkdownText`, currency/percent/number formatters & live `FyreFontRegistry` |
| 5 | `/controls` | **Controls & Dialogs** | Qt Quick Controls 2 button variants, semantic badges & Alert / Confirm / Prompt dialogs |
| 6 | `/forms` | **Forms** | Two-way `TextField`, `PasswordField`, `TextArea`, `Switch`, `CheckBox`, `RadioButton`, `Slider`, `SpinBox` |
| 7 | `/indicators` | **Indicators** | Determinate & indeterminate `ProgressBar`, `BusyIndicator` & live step controls |
| 8 | `/layout` | **Layout** | `ColumnLayout`, `RowLayout`, `GridLayout`, `Flow`, `Spacer`, `Divider`, `Card` tiers |
| 9 | `/collections` | **Collections** | `TabBar` segmented filtering over a component catalog |
| 10 | `/animations` | **Animations** | 120fps `SpringAnimation` vs `OutCubic` vs `Linear` race, `PhaseAnimator`, `AnimatedCounter`, `AnimatedVisibility` |
| 11 | `/media` | **Media** | Offline procedural PNGs (`image://fyre/aurora|sunset|emerald|broken`) & 404 fallback slot |
| 12 | `/navigation` | **Navigation** | History stack (`Detail #1` -> `Detail #2` -> `Go Back` -> `Pop to Root`) & native `Modal` Popup |
| 13 | `/lifecycle` | **Lifecycle & Offline** | VML `<head>` 4-tier lifecycle templates, PWA offline cache hit/miss, HTTP 503 & local Retry |
| 14 | `/resiliency` | **Resiliency Lab** | Live fault injection (unknown tags, casing typos, broken modifiers) with zero crashes |
| 15 | `/benchmark` | **Benchmark** | 200-op live `RenderCommit` burst across 20 rows with real `p50` / `p95` telemetry |

---

## Quick-Start VML + VSS Example

```xml
<!doctype qt+vml>
<vml>
  <head>
    <title>Omarchy Control Card</title>
    <link rel="stylesheet" type="text/qt+vss" href="/styles/qt.vss"/>
  </head>
  <body>
    <Card class="vss-showcase-card" data-accent="#7aa2f7">
      <Text class="hero-title">Hello Omarchy 4</Text>
      <Text class="hero-subtitle">Rendered natively on the Qt Quick Scene Graph.</Text>
      <Button id="launch-btn">Launch Workspace</Button>
    </Card>
  </body>
</vml>
```

---

## Build, Run & Test

Requires **Qt 6.5+** (verified with **Qt 6.12.1**), **CMake 3.24+**, **Ninja**, and a **C++20** compiler.

```bash
# Build all libraries, tests, and the FyreQtShowcase desktop app
./scripts/run-showcase.sh build

# Run all CTest / QTest suites (fyre_bridge_tests, fyre_qt_tests, fyre_showcase_tests)
./scripts/run-showcase.sh test

# Launch the interactive Omarchy 4 desktop showcase
./scripts/run-showcase.sh run --route /vss --theme tokyo-night

# Capture a live rendered screenshot of any route & theme
./scripts/run-showcase.sh screenshot --route /vss --theme tokyo-night --out /tmp/fyre-qt-vss.png
```

Direct CMake invocation:

```bash
cmake -B build -G Ninja -DCMAKE_PREFIX_PATH=/opt/homebrew
cmake --build build
ctest --test-dir build --output-on-failure
```

---

## Specifications & Shared Engine

`libs/fyre-bridge` delegates VML 2.0 parsing/serialization, VSS 1.0 Core parsing/cascade resolution, RFC 9110 `Accept` content negotiation, and the stateful local mock host to the shared Zig **`crane-mock`** engine (`third_party/crane-mock/`, refreshable via `./scripts/sync-crane-mock.sh`).

- **VML 2.0 Specification** (`text/qt+vml`): [fyre-project/vml-spec](https://github.com/fyre-project/vml-spec)
- **VSS 1.0 Specification** (`text/qt+vss` & `text/vss`): [fyre-project/vss-spec](https://github.com/fyre-project/vss-spec)
- **Shared Zig Mock Crane Engine**: [fyre-project/crane-mock](https://github.com/fyre-project/crane-mock)
- **Fyre Client Specification & Skill**: [fyre-project/client-spec](https://github.com/fyre-project/client-spec)
