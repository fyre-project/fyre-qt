#include "fyre/showcase/showcase_documents.h"

#include "fyre/bridge/types.h"

namespace fyre::showcase {

using fyre::bridge::ClientProfile;

namespace {

QString xmlEscape(const QString& input) {
    QString out = input;
    out.replace(u'&', QStringLiteral("&amp;"));
    out.replace(u'<', QStringLiteral("&lt;"));
    out.replace(u'>', QStringLiteral("&gt;"));
    out.replace(u'"', QStringLiteral("&quot;"));
    return out;
}

QString wrapDocument(const QString& title, const QString& extraHead, const QString& bodyContent) {
    return QStringLiteral(
        "<!doctype qt+vml>\n"
        "<vml>\n"
        "  <head>\n"
        "    <title>%1</title>\n"
        "    <link rel=\"stylesheet\" type=\"text/qt+vss\" href=\"/styles/qt.vss\"/>\n"
        "%2"
        "  </head>\n"
        "  <body>\n"
        "    <ColumnLayout class=\"page\" spacing=\"16\">\n"
        "%3\n"
        "    </ColumnLayout>\n"
        "  </body>\n"
        "</vml>\n")
        .arg(xmlEscape(title), extraHead, bodyContent);
}

} // namespace

QString ShowcaseDocuments::tokensVss() {
    return QStringLiteral(
R"VSS(/* Fyre Qt — Omarchy 4 / Hyprland Design Tokens (text/qt+vss) */
@layer tokens, base, components, utilities;

@layer tokens {
  :root {
    --bg: #1a1b26;
    --surface: #1f2335;
    --surface-elevated: #24283b;
    --surface-input: #16161e;
    --border: #2f3549;
    --text: #c0caf5;
    --text-secondary: #a9b4db;
    --text-muted: #8c97be;
    --accent: #7aa2f7;
    --accent-soft: #222b49;
    --accent-text: #131520;
    --success: #9ece6a;
    --warning: #e0af68;
    --danger: #f7768e;
    --info: #7dcfff;
    --card-radius: 12;
    --card-pad: 16;
  }

  @media (theme: catppuccin) {
    :root {
      --bg: #1e1e2e;
      --surface: #242437;
      --surface-elevated: #313244;
      --surface-input: #11111b;
      --border: #45475a;
      --text: #cdd6f4;
      --text-secondary: #bac2de;
      --text-muted: #9ca2bc;
      --accent: #cba6f7;
      --accent-soft: #2e2444;
      --accent-text: #11111b;
      --success: #a6e3a1;
      --warning: #f9e2af;
      --danger: #f38ba8;
      --info: #89dceb;
    }
  }

  @media (theme: nord) {
    :root {
      --bg: #2e3440;
      --surface: #3b4252;
      --surface-elevated: #434c5e;
      --surface-input: #242933;
      --border: #4c566a;
      --text: #eceff4;
      --text-secondary: #d8dee9;
      --text-muted: #b2c0d8;
      --accent: #88c0d0;
      --accent-soft: #314452;
      --accent-text: #20252e;
      --success: #a3be8c;
      --warning: #ebcb8b;
      --danger: #bf616a;
      --info: #81a1c1;
    }
  }

  @media (theme: gruvbox) {
    :root {
      --bg: #1d2021;
      --surface: #282828;
      --surface-elevated: #32302f;
      --surface-input: #141617;
      --border: #433e3b;
      --text: #ebdbb2;
      --text-secondary: #d5c4a1;
      --text-muted: #a89984;
      --accent: #fe8019;
      --accent-soft: #3b2a1d;
      --accent-text: #1d2021;
      --success: #b8bb26;
      --warning: #fabd2f;
      --danger: #fb4934;
      --info: #83a598;
    }
  }

  @media (theme: everforest) {
    :root {
      --bg: #272e33;
      --surface: #2e383c;
      --surface-elevated: #374145;
      --surface-input: #1e2326;
      --border: #475258;
      --text: #d3c6aa;
      --text-secondary: #b9b09a;
      --text-muted: #a3b0a6;
      --accent: #a7c080;
      --accent-soft: #303d31;
      --accent-text: #1e2326;
      --success: #a7c080;
      --warning: #dbbc7f;
      --danger: #e67e80;
      --info: #7fbbb3;
    }
  }

  @media (color-scheme: light) {
    :root {
      --bg: #f3f5fa;
      --surface: #ffffff;
      --surface-elevated: #f8f9fc;
      --surface-input: #eef2f8;
      --border: #d4dce8;
      --text: #182032;
      --text-secondary: #46526a;
      --text-muted: #525e75;
      --accent: #3b6cf5;
      --accent-soft: #e5eeff;
      --accent-text: #ffffff;
      --success: #1c8c50;
      --warning: #b86e14;
      --danger: #d63653;
      --info: #0f80a8;
    }
  }

  @media (target: kde) {
    :root {
      --card-radius: 10;
    }
  }

  @media (target: macos) {
    :root {
      --card-radius: 14;
    }
  }
}
)VSS");
}

QString ShowcaseDocuments::qtVss() {
    return QStringLiteral(
R"VSS(/* Fyre Qt — Core Qt Quick Stylesheet (text/qt+vss) */
@import "/styles/tokens.vss";

@layer base {
  .page {
    spacing(16);
  }

  .hero-title {
    fontSize(22);
    fontWeight(Bold);
    color(var(--text));
  }

  .hero-subtitle {
    fontSize(13);
    color(var(--text-secondary));
  }

  .section-title {
    fontSize(15);
    fontWeight(SemiBold);
    color(var(--text));
  }

  .label-muted {
    fontSize(12);
    color(var(--text-muted));
  }

  .kpi-number {
    fontSize(38);
    fontWeight(Bold);
    fontMono(true);
    color(var(--accent));
  }

  .kpi-small {
    fontSize(22);
    fontWeight(Bold);
    fontMono(true);
    color(var(--text));
  }

  .surface-card {
    background(var(--surface));
    border(width=1, color=var(--border));
    radius(var(--card-radius));
    padding(var(--card-pad));
  }

  .elevated-card {
    background(var(--surface-elevated));
    border(width=1, color=var(--accent));
    radius(var(--card-radius));
    padding(var(--card-pad));
  }
}

@layer components {
  .vss-showcase-card {
    background(var(--surface));
    border(width=1, color=var(--border));
    radius(var(--card-radius));
    padding(18);

    & .vss-card-heading {
      fontSize(16);
      fontWeight(Bold);
      color(var(--text));
    }

    & .vss-card-copy {
      fontSize(13);
      color(var(--text-secondary));
    }
  }

  .vss-showcase-card.compact {
    padding(10);
    radius(8);
  }

  .vss-showcase-card.highlight {
    background(var(--accent-soft));
    border(width=2, color=var(--accent));
  }

  .vss-showcase-card.reset-demo {
    reset;
    padding(14);
    border(width=1, color=var(--warning));
    radius(6);
  }

  .attr-accent-card[data-accent] {
    background(var(--surface));
    border(width=2, color=attr(data-accent, #7aa2f7));
    radius(12);
    padding(14);
  }

  .platform-card {
    background(var(--surface));
    border(width=1, color=var(--border));
    radius(var(--card-radius));
    padding(16);
  }

  @media (target: omarchy) {
    .platform-card.adaptive-target {
      border(width=2, color=var(--accent));
    }
  }

  @media (target: kde) {
    .platform-card.adaptive-target {
      border(width=2, color=var(--info));
    }
  }

  @media (target: macos) {
    .platform-card.adaptive-target {
      border(width=2, color=var(--success));
    }
  }

  @supports (feature(qt-quick)) {
    .supports-probe {
      background(var(--accent-soft));
      border(width=1, color=var(--accent));
      radius(10);
      padding(14);
    }
  }
}
)VSS");
}

QString ShowcaseDocuments::vmlForRoute(
    QStringView path,
    const ClientProfile& profile,
    int navHistoryDepth) {
    // 1. /counter
    if (path == u"/counter") {
        return wrapDocument(
            QStringLiteral("Counter & Live Atomic Diffs"),
            {},
            QStringLiteral(
                "      <Card class=\"surface-card\">\n"
                "        <RowLayout spacing=\"12\">\n"
                "          <Icon name=\"bolt\" size=\"34\"/>\n"
                "          <ColumnLayout spacing=\"2\" fill=\"true\">\n"
                "            <Text class=\"hero-title\">Counter &amp; Atomic RenderCommit Diffs</Text>\n"
                "            <Text class=\"hero-subtitle\">Every button press emits targeted SetText / SetAttribute ops — zero subtree rebuilds.</Text>\n"
                "          </ColumnLayout>\n"
                "          <Badge id=\"counter-status-badge\" variant=\"accent\">IDLE</Badge>\n"
                "        </RowLayout>\n"
                "      </Card>\n"
                "      <GridLayout columns=\"3\" spacing=\"12\">\n"
                "        <Card class=\"elevated-card\">\n"
                "          <Text class=\"label-muted\">LIVE COUNT</Text>\n"
                "          <AnimatedCounter id=\"counter-animated\" value=\"0\"/>\n"
                "          <Text id=\"counter-value-text\" class=\"label-muted\">Value: 0</Text>\n"
                "        </Card>\n"
                "        <Card class=\"surface-card\">\n"
                "          <Text class=\"label-muted\">ATOMIC OPS APPLIED</Text>\n"
                "          <Text id=\"counter-ops-text\" class=\"kpi-small\">0</Text>\n"
                "          <Text class=\"label-muted\">O(1) node lookup via FyreStore</Text>\n"
                "        </Card>\n"
                "        <Card class=\"surface-card\">\n"
                "          <Text class=\"label-muted\">DIALECT</Text>\n"
                "          <Text class=\"kpi-small\">qt+vml</Text>\n"
                "          <Text class=\"label-muted\">text/qt+vml • Qt Quick 6.12</Text>\n"
                "        </Card>\n"
                "      </GridLayout>\n"
                "      <Card class=\"surface-card\">\n"
                "        <Text class=\"section-title\">Mutate Live State</Text>\n"
                "        <Flow spacing=\"10\">\n"
                "          <OutlinedButton id=\"counter-dec-10\">-10</OutlinedButton>\n"
                "          <TonalButton id=\"counter-dec-1\">-1</TonalButton>\n"
                "          <Button id=\"counter-inc-1\">+1 Increment</Button>\n"
                "          <Button id=\"counter-inc-10\" variant=\"success\">+10 Burst</Button>\n"
                "          <OutlinedButton id=\"counter-reset\" variant=\"danger\">Reset</OutlinedButton>\n"
                "        </Flow>\n"
                "      </Card>"));
    }

    // 2. /desktop-native
    if (path == u"/desktop-native") {
        const QString acceptEsc = xmlEscape(profile.acceptHeader());
        const QString targetName = fyre::bridge::toWireString(profile.target);
        const QString themeName = fyre::bridge::toWireString(profile.theme);
        const QString schemeName = fyre::bridge::toWireString(profile.colorScheme);
        const QString tilingLabel = profile.tiling ? QStringLiteral("Tiling Active") : QStringLiteral("Floating WM");

        return wrapDocument(
            QStringLiteral("Desktop & Omarchy 4 Native"),
            {},
            QStringLiteral(
                "      <Card class=\"platform-card adaptive-target\">\n"
                "        <RowLayout spacing=\"12\">\n"
                "          <Icon name=\"desktop\" size=\"36\"/>\n"
                "          <ColumnLayout spacing=\"2\" fill=\"true\">\n"
                "            <Text class=\"hero-title\">Desktop &amp; Omarchy 4 Native Negotiation</Text>\n"
                "            <Text class=\"hero-subtitle\">Fyre clients advertise target desktop, Wayland compositor, tiling mode &amp; live Omarchy theme via HTTP Accept.</Text>\n"
                "          </ColumnLayout>\n"
                "          <Badge variant=\"success\">%1</Badge>\n"
                "        </RowLayout>\n"
                "        <Divider/>\n"
                "        <Text class=\"label-muted\">ACTIVE ACCEPT HEADER</Text>\n"
                "        <Code id=\"accept-header-code\">Accept: %2</Code>\n"
                "      </Card>\n"
                "      <Card class=\"surface-card\">\n"
                "        <Text class=\"section-title\">Simulate Desktop Target Platform</Text>\n"
                "        <Text class=\"label-muted\">Click any desktop environment to renegotiate ClientProfile and trigger live @media (target: ...) VSS rules.</Text>\n"
                "        <Flow spacing=\"8\">\n"
                "          <Button id=\"target-omarchy\" variant=\"%3\">Omarchy 4</Button>\n"
                "          <Button id=\"target-kde\" variant=\"%4\">KDE Plasma 6</Button>\n"
                "          <Button id=\"target-gnome\" variant=\"%5\">GNOME</Button>\n"
                "          <Button id=\"target-wayland\" variant=\"%6\">Wayland</Button>\n"
                "          <Button id=\"target-macos\" variant=\"%7\">macOS</Button>\n"
                "          <Button id=\"target-windows\" variant=\"%8\">Windows</Button>\n"
                "          <Button id=\"target-embedded\" variant=\"%9\">Embedded</Button>\n"
                "        </Flow>\n"
                "      </Card>\n"
                "      <GridLayout columns=\"3\" spacing=\"12\">\n"
                "        <Card class=\"surface-card\">\n"
                "          <Text class=\"label-muted\">COMPOSITOR</Text>\n"
                "          <Text class=\"kpi-small\">%10</Text>\n"
                "          <Text class=\"label-muted\">%11</Text>\n"
                "        </Card>\n"
                "        <Card class=\"surface-card\">\n"
                "          <Text class=\"label-muted\">OMARCHY THEME</Text>\n"
                "          <Text class=\"kpi-small\">%12</Text>\n"
                "          <Text class=\"label-muted\">color-scheme: %13</Text>\n"
                "        </Card>\n"
                "        <Card class=\"surface-card\">\n"
                "          <Text class=\"label-muted\">VIEWPORT</Text>\n"
                "          <Text class=\"kpi-small\">%14x%15</Text>\n"
                "          <Text class=\"label-muted\">Scale %16x • %17</Text>\n"
                "        </Card>\n"
                "      </GridLayout>")
                .arg(
                    targetName.toUpper(),
                    acceptEsc,
                    targetName == QLatin1StringView("omarchy") ? QStringLiteral("primary") : QStringLiteral("outlined"),
                    targetName == QLatin1StringView("kde") ? QStringLiteral("primary") : QStringLiteral("outlined"),
                    targetName == QLatin1StringView("gnome") ? QStringLiteral("primary") : QStringLiteral("outlined"),
                    targetName == QLatin1StringView("wayland") ? QStringLiteral("primary") : QStringLiteral("outlined"),
                    targetName == QLatin1StringView("macos") ? QStringLiteral("primary") : QStringLiteral("outlined"),
                    targetName == QLatin1StringView("windows") ? QStringLiteral("primary") : QStringLiteral("outlined"),
                    targetName == QLatin1StringView("embedded") ? QStringLiteral("primary") : QStringLiteral("outlined"))
                .arg(
                    xmlEscape(profile.compositor),
                    tilingLabel,
                    themeName,
                    schemeName,
                    QString::number(profile.width),
                    QString::number(profile.height),
                    QString::number(profile.scale, 'f', 1),
                    xmlEscape(profile.osVersion)));
    }

    // 3. /vss
    if (path == u"/vss") {
        const QString inlineStyle = QStringLiteral(
            "    <style type=\"text/qt+vss\"><![CDATA[\n"
            "@layer utilities {\n"
            "  .inline-vss-pill {\n"
            "    background(var(--accent-soft));\n"
            "    border(width=1, color=var(--accent));\n"
            "    radius(10);\n"
            "    padding(horizontal=14, vertical=10);\n"
            "  }\n"
            "}\n"
            "]]></style>\n");

        return wrapDocument(
            QStringLiteral("View Style Sheets (VSS 1.0 Core)"),
            inlineStyle,
            QStringLiteral(
                "      <Card class=\"surface-card\">\n"
                "        <RowLayout spacing=\"12\">\n"
                "          <Icon name=\"palette\" size=\"34\"/>\n"
                "          <ColumnLayout spacing=\"2\" fill=\"true\">\n"
                "            <Text class=\"hero-title\">View Style Sheets (VSS 1.0 Core)</Text>\n"
                "            <Text class=\"hero-subtitle\">External /styles/qt.vss + @import /styles/tokens.vss + inline &lt;style&gt;, @layer, @media, @supports, &amp; nesting, var(), attr(), and reset;.</Text>\n"
                "          </ColumnLayout>\n"
                "          <Badge variant=\"info\">text/qt+vss</Badge>\n"
                "        </RowLayout>\n"
                "      </Card>\n"
                "      <Card id=\"vss-target-card\" class=\"vss-showcase-card\">\n"
                "        <RowLayout spacing=\"10\">\n"
                "          <Text class=\"vss-card-heading\" fill=\"true\">Live Cascading Target Card</Text>\n"
                "          <Badge id=\"vss-state-badge\" variant=\"accent\">DEFAULT</Badge>\n"
                "        </RowLayout>\n"
                "        <Text class=\"vss-card-copy\">Toggle Compact, Highlight, Omarchy Theme, or Reset below — LocalVssEngine recalculates cascade order, specificity, layers, and emits minimal SetInternedStyles ops.</Text>\n"
                "        <Flow spacing=\"8\">\n"
                "          <TonalButton id=\"vss-toggle-compact\">Toggle Compact</TonalButton>\n"
                "          <TonalButton id=\"vss-toggle-highlight\">Toggle Highlight</TonalButton>\n"
                "          <Button id=\"vss-cycle-theme\">Cycle Omarchy Theme</Button>\n"
                "          <OutlinedButton id=\"vss-toggle-reset\" variant=\"warning\">Toggle reset;</OutlinedButton>\n"
                "        </Flow>\n"
                "      </Card>\n"
                "      <GridLayout columns=\"2\" spacing=\"12\">\n"
                "        <Card class=\"attr-accent-card\" data-accent=\"#9ece6a\">\n"
                "          <Text class=\"section-title\">attr(data-accent) Border</Text>\n"
                "          <Text class=\"label-muted\">Border color is expanded dynamically from data-accent=\"#9ece6a\" by LocalVssEngine.</Text>\n"
                "        </Card>\n"
                "        <Card class=\"supports-probe\">\n"
                "          <Text class=\"section-title\">@supports (feature(qt-quick))</Text>\n"
                "          <Text class=\"label-muted\">Matched against DialectCapabilities::qtDefault() with cached evaluation.</Text>\n"
                "        </Card>\n"
                "      </GridLayout>\n"
                "      <Card class=\"inline-vss-pill\">\n"
                "        <Text class=\"label-muted\">INLINE &lt;style type=\"text/qt+vss\"&gt; LAYER</Text>\n"
                "        <Text>This card is styled by an inline @layer utilities rule merged after /styles/qt.vss and /styles/tokens.vss.</Text>\n"
                "      </Card>"));
    }

    // 4. /typography
    if (path == u"/typography") {
        return wrapDocument(
            QStringLiteral("Typography, Fonts, Markdown & Formatters"),
            QStringLiteral("    <FontFace family=\"FyreShowcaseMono\" src=\"system://Menlo\" weight=\"500\"/>\n"),
            QStringLiteral(
                "      <Card class=\"surface-card\">\n"
                "        <Text class=\"hero-title\">Typography, Fonts, Markdown &amp; Formatters</Text>\n"
                "        <Text class=\"hero-subtitle\">Native Qt font hierarchy, Text.MarkdownText rendering, currency/percent/number formatters &amp; live FyreFontRegistry.</Text>\n"
                "      </Card>\n"
                "      <GridLayout columns=\"2\" spacing=\"12\">\n"
                "        <Card class=\"surface-card\">\n"
                "          <Text class=\"section-title\">Markdown Support</Text>\n"
                "          <Markdown>**Fyre Qt** renders native *Markdown* with `inline code` and crisp **Omarchy** styling.\n\n- Zero webviews — pure Qt Quick Scene Graph\n- Live **VSS 1.0** theme tokens\n- Atomic `RenderCommit` updates</Markdown>\n"
                "        </Card>\n"
                "        <Card class=\"surface-card\">\n"
                "          <Text class=\"section-title\">Built-In Value Formatters</Text>\n"
                "          <RowLayout spacing=\"10\"><Text class=\"label-muted\" fill=\"true\">Currency (USD)</Text><Text format=\"currency\" currency=\"USD\" weight=\"bold\">42850.75</Text></RowLayout>\n"
                "          <RowLayout spacing=\"10\"><Text class=\"label-muted\" fill=\"true\">Currency (EUR)</Text><Text format=\"currency\" currency=\"EUR\" weight=\"bold\">1999.5</Text></RowLayout>\n"
                "          <RowLayout spacing=\"10\"><Text class=\"label-muted\" fill=\"true\">Percent</Text><Text format=\"percent\" weight=\"bold\">0.986</Text></RowLayout>\n"
                "          <RowLayout spacing=\"10\"><Text class=\"label-muted\" fill=\"true\">Grouped Number</Text><Text format=\"number\" weight=\"bold\">1284560</Text></RowLayout>\n"
                "        </Card>\n"
                "      </GridLayout>\n"
                "      <Card class=\"surface-card\">\n"
                "        <RowLayout spacing=\"10\">\n"
                "          <Text class=\"section-title\" fill=\"true\">Live FontFace Registry</Text>\n"
                "          <Badge id=\"font-registry-badge\" variant=\"success\">LOADED: 1</Badge>\n"
                "        </RowLayout>\n"
                "        <Text id=\"font-sample-text\" style=\"fontFamily('FyreShowcaseMono'); fontSize(15);\">The quick brown fox jumps over the lazy dog — 0123456789</Text>\n"
                "        <Flow spacing=\"8\">\n"
                "          <Button id=\"font-register-editorial\">Register Editorial Serif</Button>\n"
                "          <OutlinedButton id=\"font-clear-all\" variant=\"danger\">Clear Remote Fonts</OutlinedButton>\n"
                "        </Flow>\n"
                "      </Card>"));
    }

    // 5. /controls
    if (path == u"/controls") {
        return wrapDocument(
            QStringLiteral("Qt Quick Controls 2 & Modal Dialogs"),
            {},
            QStringLiteral(
                "      <Card class=\"surface-card\">\n"
                "        <Text class=\"hero-title\">Qt Quick Controls 2 &amp; Dialog Bridge</Text>\n"
                "        <Text class=\"hero-subtitle\">Every button variant, status chip, and host-driven Alert / Confirm / Prompt modal dialog.</Text>\n"
                "      </Card>\n"
                "      <Card class=\"surface-card\">\n"
                "        <RowLayout spacing=\"10\">\n"
                "          <Text class=\"section-title\" fill=\"true\">Button Variants</Text>\n"
                "          <Badge id=\"ctrl-btn-badge\" variant=\"accent\">0 CLICKS</Badge>\n"
                "        </RowLayout>\n"
                "        <Text id=\"ctrl-btn-status\" class=\"label-muted\">Click any button variant to dispatch Activate.</Text>\n"
                "        <Flow spacing=\"10\">\n"
                "          <Button id=\"ctrl-btn-primary\">Primary Button</Button>\n"
                "          <TonalButton id=\"ctrl-btn-tonal\">Tonal Button</TonalButton>\n"
                "          <OutlinedButton id=\"ctrl-btn-outlined\">Outlined Button</OutlinedButton>\n"
                "          <TextButton id=\"ctrl-btn-text\">Text Button</TextButton>\n"
                "          <IconButton id=\"ctrl-btn-icon\" icon=\"sparkle\"/>\n"
                "          <Button disabled=\"true\">Disabled</Button>\n"
                "        </Flow>\n"
                "      </Card>\n"
                "      <Card class=\"surface-card\">\n"
                "        <Text class=\"section-title\">Semantic Chips &amp; Badges</Text>\n"
                "        <Flow spacing=\"8\">\n"
                "          <Badge variant=\"accent\">Omarchy 4</Badge>\n"
                "          <Badge variant=\"success\">Connected</Badge>\n"
                "          <Badge variant=\"info\">Qt 6.12</Badge>\n"
                "          <Badge variant=\"warning\">Degraded</Badge>\n"
                "          <Badge variant=\"danger\">Critical</Badge>\n"
                "          <Badge variant=\"neutral\">Wayland</Badge>\n"
                "        </Flow>\n"
                "      </Card>\n"
                "      <Card class=\"elevated-card\">\n"
                "        <Text class=\"section-title\">Native Host Dialog Bridge</Text>\n"
                "        <Text id=\"controls-dialog-result\" class=\"label-muted\">No dialog triggered yet.</Text>\n"
                "        <Flow spacing=\"10\">\n"
                "          <Button id=\"controls-open-alert\">Open Alert</Button>\n"
                "          <TonalButton id=\"controls-open-confirm\" variant=\"warning\">Open Confirm</TonalButton>\n"
                "          <Button id=\"controls-open-prompt\" variant=\"info\">Open Prompt</Button>\n"
                "        </Flow>\n"
                "      </Card>"));
    }

    // 6. /forms
    if (path == u"/forms") {
        return wrapDocument(
            QStringLiteral("Two-Way Form Controls"),
            {},
            QStringLiteral(
                "      <Card class=\"surface-card\">\n"
                "        <Text class=\"hero-title\">Two-Way Form Controls</Text>\n"
                "        <Text class=\"hero-subtitle\">Edits dispatch InputEvent::EditControl directly to the host while preserving native focus and cursor state.</Text>\n"
                "      </Card>\n"
                "      <GridLayout columns=\"2\" spacing=\"12\">\n"
                "        <Card class=\"surface-card\">\n"
                "          <Text class=\"section-title\">Identity &amp; Notes</Text>\n"
                "          <Text class=\"label-muted\">DISPLAY NAME</Text>\n"
                "          <TextField id=\"form-name\" value=\"Ada Lovelace\" placeholder=\"Your name\"/>\n"
                "          <Text class=\"label-muted\">PASSPHRASE</Text>\n"
                "          <PasswordField id=\"form-pass\" value=\"omarchy-4\" placeholder=\"Secret passphrase\"/>\n"
                "          <Text class=\"label-muted\">SESSION NOTES</Text>\n"
                "          <TextArea id=\"form-notes\" value=\"Native Qt Quick over Hyprland Wayland.\" height=\"76\"/>\n"
                "        </Card>\n"
                "        <Card class=\"surface-card\">\n"
                "          <Text class=\"section-title\">Switches, Radios &amp; Sliders</Text>\n"
                "          <Switch id=\"form-layer-shell\" checked=\"true\">Wayland Layer Shell</Switch>\n"
                "          <CheckBox id=\"form-reconnect\" checked=\"true\">Auto-reconnect WebSocket</CheckBox>\n"
                "          <Divider/>\n"
                "          <Text class=\"label-muted\">PREFERRED PRESET</Text>\n"
                "          <RowLayout spacing=\"12\">\n"
                "            <RadioButton id=\"form-radio-tokyo\" checked=\"true\">Tokyo Night</RadioButton>\n"
                "            <RadioButton id=\"form-radio-cat\" checked=\"false\">Catppuccin</RadioButton>\n"
                "            <RadioButton id=\"form-radio-nord\" checked=\"false\">Nord</RadioButton>\n"
                "          </RowLayout>\n"
                "          <RowLayout spacing=\"10\">\n"
                "            <Text class=\"label-muted\">WINDOW OPACITY</Text>\n"
                "            <Spacer/>\n"
                "            <Badge id=\"form-opacity-badge\" variant=\"accent\">92%</Badge>\n"
                "          </RowLayout>\n"
                "          <Slider id=\"form-opacity\" from=\"50\" to=\"100\" stepSize=\"1\" value=\"92\"/>\n"
                "          <RowLayout spacing=\"10\">\n"
                "            <Text class=\"label-muted\" fill=\"true\">WORKER THREADS</Text>\n"
                "            <SpinBox id=\"form-threads\" from=\"1\" to=\"16\" value=\"4\"/>\n"
                "          </RowLayout>\n"
                "        </Card>\n"
                "      </GridLayout>\n"
                "      <Card class=\"elevated-card\">\n"
                "        <RowLayout spacing=\"10\">\n"
                "          <Text class=\"section-title\" fill=\"true\">Live Server Echo</Text>\n"
                "          <OutlinedButton id=\"form-reset\" variant=\"danger\">Reset Form</OutlinedButton>\n"
                "        </RowLayout>\n"
                "        <Code id=\"form-echo-code\">name=&quot;Ada Lovelace&quot; | pass=9 chars | layerShell=true | autoReconnect=true | preset=Tokyo Night | opacity=92% | threads=4</Code>\n"
                "      </Card>"));
    }

    // 7. /indicators
    if (path == u"/indicators") {
        return wrapDocument(
            QStringLiteral("Indicators & Progress Controls"),
            {},
            QStringLiteral(
                "      <Card class=\"surface-card\">\n"
                "        <Text class=\"hero-title\">Progress, Busy Indicators &amp; Status Telemetry</Text>\n"
                "        <Text class=\"hero-subtitle\">Smooth animated ProgressBar, rotating BusyIndicator, and live step mutations.</Text>\n"
                "      </Card>\n"
                "      <Card class=\"surface-card\">\n"
                "        <RowLayout spacing=\"10\">\n"
                "          <Text class=\"section-title\" fill=\"true\">Determinate Sync Pipeline</Text>\n"
                "          <Badge id=\"ind-progress-badge\" variant=\"accent\">40%</Badge>\n"
                "        </RowLayout>\n"
                "        <ProgressBar id=\"ind-progress-bar\" value=\"0.40\"/>\n"
                "        <Flow spacing=\"8\">\n"
                "          <OutlinedButton id=\"ind-step-down\">-10%</OutlinedButton>\n"
                "          <Button id=\"ind-step-up\">+10%</Button>\n"
                "          <TonalButton id=\"ind-complete\" variant=\"success\">Complete (100%)</TonalButton>\n"
                "          <OutlinedButton id=\"ind-reset\">Reset (0%)</OutlinedButton>\n"
                "        </Flow>\n"
                "      </Card>\n"
                "      <GridLayout columns=\"2\" spacing=\"12\">\n"
                "        <Card class=\"surface-card\">\n"
                "          <RowLayout spacing=\"14\">\n"
                "            <BusyIndicator id=\"ind-busy\" running=\"true\" size=\"34\"/>\n"
                "            <ColumnLayout spacing=\"4\" fill=\"true\">\n"
                "              <Text class=\"section-title\">Background Worker</Text>\n"
                "              <Text id=\"ind-busy-label\" class=\"label-muted\">Status: Running</Text>\n"
                "            </ColumnLayout>\n"
                "            <TonalButton id=\"ind-toggle-busy\">Pause</TonalButton>\n"
                "          </RowLayout>\n"
                "        </Card>\n"
                "        <Card class=\"surface-card\">\n"
                "          <Text class=\"section-title\">Indeterminate Activity</Text>\n"
                "          <ProgressBar indeterminate=\"true\"/>\n"
                "          <Flow spacing=\"6\">\n"
                "            <Badge variant=\"success\">BRIDGE OK</Badge>\n"
                "            <Badge variant=\"info\">VSS READY</Badge>\n"
                "            <Badge variant=\"warning\">SYNCING</Badge>\n"
                "          </Flow>\n"
                "        </Card>\n"
                "      </GridLayout>"));
    }

    // 8. /layout
    if (path == u"/layout") {
        return wrapDocument(
            QStringLiteral("Layouts & Surface Cards"),
            {},
            QStringLiteral(
                "      <Card class=\"surface-card\">\n"
                "        <Text class=\"hero-title\">Qt Quick Layouts &amp; Surface Hierarchy</Text>\n"
                "        <Text class=\"hero-subtitle\">Native ColumnLayout, RowLayout, GridLayout, Flow, Divider, Spacer, and Card tiers.</Text>\n"
                "      </Card>\n"
                "      <GridLayout columns=\"3\" spacing=\"12\">\n"
                "        <Card>\n"
                "          <Badge variant=\"accent\">Card</Badge>\n"
                "          <Text class=\"section-title\">Standard Surface</Text>\n"
                "          <Text class=\"label-muted\">Subtle border and primary card elevation.</Text>\n"
                "        </Card>\n"
                "        <ElevatedCard>\n"
                "          <Badge variant=\"info\">ElevatedCard</Badge>\n"
                "          <Text class=\"section-title\">Elevated Surface</Text>\n"
                "          <Text class=\"label-muted\">Accent border highlight for key KPI focus.</Text>\n"
                "        </ElevatedCard>\n"
                "        <OutlinedCard>\n"
                "          <Badge variant=\"neutral\">OutlinedCard</Badge>\n"
                "          <Text class=\"section-title\">Outlined Frame</Text>\n"
                "          <Text class=\"label-muted\">Transparent fill with crisp hairline stroke.</Text>\n"
                "        </OutlinedCard>\n"
                "      </GridLayout>\n"
                "      <Card class=\"surface-card\">\n"
                "        <Text class=\"section-title\">RowLayout + Flexible Spacer</Text>\n"
                "        <RowLayout spacing=\"10\">\n"
                "          <Icon name=\"layers\" size=\"28\"/>\n"
                "          <Text>Leading Anchor</Text>\n"
                "          <Spacer/>\n"
                "          <Badge variant=\"success\">Aligned Trailing</Badge>\n"
                "        </RowLayout>\n"
                "        <Divider/>\n"
                "        <Text class=\"section-title\">Flow Tag Cloud</Text>\n"
                "        <Flow spacing=\"8\">\n"
                "          <Badge variant=\"accent\">ColumnLayout</Badge>\n"
                "          <Badge variant=\"accent\">RowLayout</Badge>\n"
                "          <Badge variant=\"info\">GridLayout</Badge>\n"
                "          <Badge variant=\"info\">Flow</Badge>\n"
                "          <Badge variant=\"success\">ScrollView</Badge>\n"
                "          <Badge variant=\"warning\">Spacer</Badge>\n"
                "          <Badge variant=\"neutral\">Divider</Badge>\n"
                "          <Badge variant=\"neutral\">Surface</Badge>\n"
                "        </Flow>\n"
                "      </Card>"));
    }

    // 9. /collections
    if (path == u"/collections") {
        return wrapDocument(
            QStringLiteral("Lists, TabBar & Filterable Catalog"),
            {},
            QStringLiteral(
                "      <Card class=\"surface-card\">\n"
                "        <RowLayout spacing=\"12\">\n"
                "          <ColumnLayout spacing=\"2\" fill=\"true\">\n"
                "            <Text class=\"hero-title\">Collections &amp; TabBar Filter</Text>\n"
                "            <Text class=\"hero-subtitle\">Click a TabBar segment to filter the native Qt Quick catalog live via atomic visibility diffs.</Text>\n"
                "          </ColumnLayout>\n"
                "          <Badge id=\"col-count-badge\" variant=\"accent\">6 ITEMS</Badge>\n"
                "        </RowLayout>\n"
                "        <TabBar>\n"
                "          <TabButton id=\"col-tab-all\" checked=\"true\">All (6)</TabButton>\n"
                "          <TabButton id=\"col-tab-layout\" checked=\"false\">Layouts (2)</TabButton>\n"
                "          <TabButton id=\"col-tab-controls\" checked=\"false\">Controls (2)</TabButton>\n"
                "          <TabButton id=\"col-tab-media\" checked=\"false\">Media (2)</TabButton>\n"
                "        </TabBar>\n"
                "      </Card>\n"
                "      <ColumnLayout id=\"col-list\" spacing=\"10\">\n"
                "        <Card id=\"col-item-1\" class=\"surface-card\"><RowLayout spacing=\"12\"><Icon name=\"layers\"/><ColumnLayout spacing=\"2\" fill=\"true\"><Text class=\"section-title\">ColumnLayout &amp; GridLayout</Text><Text class=\"label-muted\">Responsive Qt Quick Layouts engine with zero overlap</Text></ColumnLayout><Badge variant=\"info\">LAYOUT</Badge></RowLayout></Card>\n"
                "        <Card id=\"col-item-2\" class=\"surface-card\"><RowLayout spacing=\"12\"><Icon name=\"layers\"/><ColumnLayout spacing=\"2\" fill=\"true\"><Text class=\"section-title\">Flow &amp; ScrollView</Text><Text class=\"label-muted\">Wrapping pill rows and hardware-accelerated kinetic scroll</Text></ColumnLayout><Badge variant=\"info\">LAYOUT</Badge></RowLayout></Card>\n"
                "        <Card id=\"col-item-3\" class=\"surface-card\"><RowLayout spacing=\"12\"><Icon name=\"sliders\"/><ColumnLayout spacing=\"2\" fill=\"true\"><Text class=\"section-title\">TextField &amp; Slider</Text><Text class=\"label-muted\">Two-way EditControl bindings preserving focus &amp; caret</Text></ColumnLayout><Badge variant=\"accent\">CONTROLS</Badge></RowLayout></Card>\n"
                "        <Card id=\"col-item-4\" class=\"surface-card\"><RowLayout spacing=\"12\"><Icon name=\"sliders\"/><ColumnLayout spacing=\"2\" fill=\"true\"><Text class=\"section-title\">Switch, CheckBox &amp; RadioButton</Text><Text class=\"label-muted\">Omarchy-styled Qt Quick Controls 2 boolean inputs</Text></ColumnLayout><Badge variant=\"accent\">CONTROLS</Badge></RowLayout></Card>\n"
                "        <Card id=\"col-item-5\" class=\"surface-card\"><RowLayout spacing=\"12\"><Icon name=\"image\"/><ColumnLayout spacing=\"2\" fill=\"true\"><Text class=\"section-title\">Procedural Image Provider</Text><Text class=\"label-muted\">Offline image://fyre/* artwork with 404 fallback slot</Text></ColumnLayout><Badge variant=\"success\">MEDIA</Badge></RowLayout></Card>\n"
                "        <Card id=\"col-item-6\" class=\"surface-card\"><RowLayout spacing=\"12\"><Icon name=\"play\"/><ColumnLayout spacing=\"2\" fill=\"true\"><Text class=\"section-title\">SpringAnimation &amp; PhaseAnimator</Text><Text class=\"label-muted\">120fps render-thread animations with preserved node identity</Text></ColumnLayout><Badge variant=\"success\">MEDIA</Badge></RowLayout></Card>\n"
                "      </ColumnLayout>"));
    }

    // 10. /animations
    if (path == u"/animations") {
        return wrapDocument(
            QStringLiteral("120fps Qt Quick Animations"),
            {},
            QStringLiteral(
                "      <Card class=\"surface-card\">\n"
                "        <Text class=\"hero-title\">120fps Qt Quick Animations</Text>\n"
                "        <Text class=\"hero-subtitle\">Real Qt Quick SpringAnimation, NumberAnimation, PhaseAnimator, AnimatedCounter &amp; AnimatedVisibility — preserved across atomic RenderCommits.</Text>\n"
                "      </Card>\n"
                "      <Card class=\"surface-card\">\n"
                "        <RowLayout spacing=\"10\">\n"
                "          <Text class=\"section-title\" fill=\"true\">Curve Race (Spring vs OutCubic vs Linear)</Text>\n"
                "          <Button id=\"anim-race-toggle\">Run Race</Button>\n"
                "        </RowLayout>\n"
                "        <Text class=\"label-muted\">SPRING (spring: 3.4, damping: 0.26)</Text>\n"
                "        <AnimatedBox id=\"anim-box-spring\" curve=\"spring\" offsetX=\"0.0\" variant=\"accent\">Spring</AnimatedBox>\n"
                "        <Text class=\"label-muted\">EASE OUT CUBIC (520ms)</Text>\n"
                "        <AnimatedBox id=\"anim-box-cubic\" curve=\"cubic\" offsetX=\"0.0\" variant=\"info\">Cubic</AnimatedBox>\n"
                "        <Text class=\"label-muted\">LINEAR (520ms)</Text>\n"
                "        <AnimatedBox id=\"anim-box-linear\" curve=\"linear\" offsetX=\"0.0\" variant=\"success\">Linear</AnimatedBox>\n"
                "      </Card>\n"
                "      <GridLayout columns=\"2\" spacing=\"12\">\n"
                "        <Card class=\"surface-card\">\n"
                "          <RowLayout spacing=\"14\">\n"
                "            <PhaseAnimator id=\"anim-phase\" running=\"true\"/>\n"
                "            <ColumnLayout spacing=\"4\" fill=\"true\">\n"
                "              <Text class=\"section-title\">PhaseAnimator Loop</Text>\n"
                "              <Text class=\"label-muted\">Continuous SequentialAnimation pulse &amp; spin.</Text>\n"
                "              <TonalButton id=\"anim-phase-toggle\">Pause Loop</TonalButton>\n"
                "            </ColumnLayout>\n"
                "          </RowLayout>\n"
                "        </Card>\n"
                "        <Card class=\"surface-card\">\n"
                "          <Text class=\"section-title\">AnimatedCounter &amp; Flip</Text>\n"
                "          <RowLayout spacing=\"10\">\n"
                "            <AnimatedCounter id=\"anim-counter\" value=\"1200\" prefix=\"$\"/>\n"
                "            <Spacer/>\n"
                "            <Button id=\"anim-counter-bump\">+250</Button>\n"
                "            <TonalButton id=\"anim-flip-btn\">Flip</TonalButton>\n"
                "          </RowLayout>\n"
                "          <AnimatedBox id=\"anim-flip-box\" curve=\"cubic\" offsetX=\"0.0\" targetRotation=\"0\" targetScale=\"1.0\" variant=\"warning\">Card</AnimatedBox>\n"
                "        </Card>\n"
                "      </GridLayout>\n"
                "      <Card class=\"surface-card\">\n"
                "        <RowLayout spacing=\"10\">\n"
                "          <Text class=\"section-title\" fill=\"true\">AnimatedVisibility Drawer</Text>\n"
                "          <OutlinedButton id=\"anim-drawer-toggle\">Collapse</OutlinedButton>\n"
                "        </RowLayout>\n"
                "        <AnimatedVisibility id=\"anim-drawer\" shown=\"true\">\n"
                "          <Card class=\"elevated-card\">\n"
                "            <Text>Smoothly interpolates implicitHeight &amp; opacity with zero layout jitter.</Text>\n"
                "          </Card>\n"
                "        </AnimatedVisibility>\n"
                "      </Card>"));
    }

    // 11. /media
    if (path == u"/media") {
        return wrapDocument(
            QStringLiteral("Procedural Images & Icons"),
            {},
            QStringLiteral(
                "      <Card class=\"surface-card\">\n"
                "        <Text class=\"hero-title\">Offline Procedural Images &amp; Error Slots</Text>\n"
                "        <Text class=\"hero-subtitle\">Served locally via FyreProceduralImageProvider (image://fyre/*) — 100% deterministic with zero external network flakiness.</Text>\n"
                "      </Card>\n"
                "      <GridLayout columns=\"2\" spacing=\"12\">\n"
                "        <Card class=\"surface-card\">\n"
                "          <Image source=\"image://fyre/aurora\" width=\"380\" height=\"150\" fill=\"true\"/>\n"
                "          <RowLayout><Text class=\"section-title\" fill=\"true\">Aurora Borealis</Text><Badge variant=\"info\">image://fyre/aurora</Badge></RowLayout>\n"
                "        </Card>\n"
                "        <Card class=\"surface-card\">\n"
                "          <Image source=\"image://fyre/sunset\" width=\"380\" height=\"150\" fill=\"true\"/>\n"
                "          <RowLayout><Text class=\"section-title\" fill=\"true\">Gruvbox Dusk</Text><Badge variant=\"warning\">image://fyre/sunset</Badge></RowLayout>\n"
                "        </Card>\n"
                "        <Card class=\"surface-card\">\n"
                "          <Image source=\"image://fyre/emerald\" width=\"380\" height=\"150\" fill=\"true\"/>\n"
                "          <RowLayout><Text class=\"section-title\" fill=\"true\">Everforest Facets</Text><Badge variant=\"success\">image://fyre/emerald</Badge></RowLayout>\n"
                "        </Card>\n"
                "        <Card class=\"surface-card\">\n"
                "          <Image source=\"image://fyre/broken\" width=\"380\" height=\"150\" fill=\"true\" errorText=\"Simulated 404 Image Fallback\"/>\n"
                "          <RowLayout><Text class=\"section-title\" fill=\"true\">404 Error Slot</Text><Badge variant=\"danger\">image://fyre/broken</Badge></RowLayout>\n"
                "        </Card>\n"
                "      </GridLayout>\n"
                "      <Card class=\"surface-card\">\n"
                "        <Text class=\"section-title\">Vector / Glyph Icon Set</Text>\n"
                "        <Flow spacing=\"10\">\n"
                "          <Icon name=\"rocket\" size=\"34\" variant=\"accent\"/>\n"
                "          <Icon name=\"sparkle\" size=\"34\" variant=\"info\"/>\n"
                "          <Icon name=\"check\" size=\"34\" variant=\"success\"/>\n"
                "          <Icon name=\"warning\" size=\"34\" variant=\"warning\"/>\n"
                "          <Icon name=\"error\" size=\"34\" variant=\"danger\"/>\n"
                "          <Icon name=\"terminal\" size=\"34\" variant=\"accent\"/>\n"
                "          <Icon name=\"palette\" size=\"34\" variant=\"info\"/>\n"
                "          <Icon name=\"shield\" size=\"34\" variant=\"success\"/>\n"
                "          <Icon name=\"compass\" size=\"34\" variant=\"warning\"/>\n"
                "          <Icon name=\"desktop\" size=\"34\" variant=\"accent\"/>\n"
                "        </Flow>\n"
                "      </Card>"));
    }

    // 12. /navigation (+ Detail #1 & Detail #2 subroutes)
    if (path == u"/navigation") {
        return wrapDocument(
            QStringLiteral("Navigation, History Stack & Modals"),
            {},
            QStringLiteral(
                "      <Card class=\"surface-card\">\n"
                "        <RowLayout spacing=\"12\">\n"
                "          <Icon name=\"compass\" size=\"34\"/>\n"
                "          <ColumnLayout spacing=\"2\" fill=\"true\">\n"
                "            <Text class=\"hero-title\">Navigation Stack &amp; Modal Overlays</Text>\n"
                "            <Text class=\"hero-subtitle\">Push nested detail routes onto the real tab history stack, pop back, or present native Qt Quick Popups.</Text>\n"
                "          </ColumnLayout>\n"
                "          <Badge id=\"nav-depth-badge\" variant=\"accent\">DEPTH: %1</Badge>\n"
                "        </RowLayout>\n"
                "      </Card>\n"
                "      <Card class=\"surface-card\">\n"
                "        <Text class=\"section-title\">History Stack Navigation</Text>\n"
                "        <Text class=\"label-muted\">Current route: /navigation (Root)</Text>\n"
                "        <Flow spacing=\"10\">\n"
                "          <Button id=\"nav-push-detail-1\">Push Detail #1</Button>\n"
                "          <Link href=\"/navigation/detail/1\">Link to /navigation/detail/1</Link>\n"
                "        </Flow>\n"
                "      </Card>\n"
                "      <Card class=\"surface-card\">\n"
                "        <Text class=\"section-title\">Modal Sheet &amp; Dialog Overlays</Text>\n"
                "        <Flow spacing=\"10\">\n"
                "          <TonalButton id=\"nav-open-modal\">Open Modal Sheet</TonalButton>\n"
                "          <OutlinedButton id=\"nav-open-confirm\" variant=\"warning\">Trigger Confirm Dialog</OutlinedButton>\n"
                "        </Flow>\n"
                "      </Card>\n"
                "      <Modal id=\"nav-modal\" title=\"Omarchy Workspace Sheet\" open=\"false\">\n"
                "        <Text>This modal sheet is rendered as a native Qt Quick Popup anchored to Overlay.overlay.</Text>\n"
                "        <Badge variant=\"info\">Native Qt Quick Controls 2 Popup</Badge>\n"
                "        <Button id=\"nav-close-modal\">Close Sheet</Button>\n"
                "      </Modal>")
                .arg(navHistoryDepth));
    }

    if (path == u"/navigation/detail/1") {
        return wrapDocument(
            QStringLiteral("Navigation — Detail #1"),
            {},
            QStringLiteral(
                "      <Card class=\"elevated-card\">\n"
                "        <RowLayout spacing=\"12\">\n"
                "          <Badge variant=\"info\">DETAIL #1</Badge>\n"
                "          <Text class=\"hero-title\" fill=\"true\">/navigation/detail/1</Text>\n"
                "          <Badge variant=\"accent\">DEPTH: %1</Badge>\n"
                "        </RowLayout>\n"
                "        <Text class=\"hero-subtitle\">You navigated down 1 level in the tab history stack.</Text>\n"
                "        <Flow spacing=\"10\">\n"
                "          <Button id=\"nav-push-detail-2\">Push Detail #2</Button>\n"
                "          <TonalButton id=\"nav-go-back\">Go Back</TonalButton>\n"
                "          <OutlinedButton id=\"nav-pop-root\" variant=\"warning\">Pop to Root</OutlinedButton>\n"
                "        </Flow>\n"
                "      </Card>")
                .arg(navHistoryDepth));
    }

    if (path == u"/navigation/detail/2") {
        return wrapDocument(
            QStringLiteral("Navigation — Detail #2"),
            {},
            QStringLiteral(
                "      <Card class=\"elevated-card\">\n"
                "        <RowLayout spacing=\"12\">\n"
                "          <Badge variant=\"success\">DETAIL #2</Badge>\n"
                "          <Text class=\"hero-title\" fill=\"true\">/navigation/detail/2</Text>\n"
                "          <Badge variant=\"accent\">DEPTH: %1</Badge>\n"
                "        </RowLayout>\n"
                "        <Text class=\"hero-subtitle\">Deepest level reached! Use Go Back to return to Detail #1 or Pop to Root to unwind the entire stack.</Text>\n"
                "        <Flow spacing=\"10\">\n"
                "          <TonalButton id=\"nav-go-back\">Go Back</TonalButton>\n"
                "          <Button id=\"nav-pop-root\" variant=\"warning\">Pop to Root</Button>\n"
                "        </Flow>\n"
                "      </Card>")
                .arg(navHistoryDepth));
    }

    // 13. /lifecycle
    if (path == u"/lifecycle") {
        const QString lifecycleTemplatesHead = QStringLiteral(
            "    <template name=\"disconnected\" presentation=\"overlay\">\n"
            "      <ColumnLayout spacing=\"10\">\n"
            "        <Text style=\"fontSize(16); fontWeight(Bold);\">Offline — Connection Paused</Text>\n"
            "        <Text context=\"errorMessage\" role=\"secondary\"/>\n"
            "        <Code context=\"failedURL\"/>\n"
            "      </ColumnLayout>\n"
            "    </template>\n"
            "    <template name=\"error\" presentation=\"replace\">\n"
            "      <ColumnLayout spacing=\"14\">\n"
            "        <Card class=\"elevated-card\">\n"
            "          <RowLayout spacing=\"10\">\n"
            "            <Icon name=\"error\" size=\"34\" variant=\"danger\"/>\n"
            "            <ColumnLayout spacing=\"2\" fill=\"true\">\n"
            "              <Text style=\"fontSize(18); fontWeight(Bold);\">Server Returned Error</Text>\n"
            "              <Text context=\"errorMessage\" role=\"secondary\"/>\n"
            "            </ColumnLayout>\n"
            "            <Badge variant=\"danger\" context=\"statusCode\"/>\n"
            "          </RowLayout>\n"
            "          <Code context=\"failedURL\"/>\n"
            "          <Flow spacing=\"10\">\n"
            "            <Button action=\"retry\">Retry Now</Button>\n"
            "            <OutlinedButton action=\"back\">Go Back</OutlinedButton>\n"
            "          </Flow>\n"
            "        </Card>\n"
            "      </ColumnLayout>\n"
            "    </template>\n");

        return wrapDocument(
            QStringLiteral("Lifecycle Templates & PWA Offline Cache"),
            lifecycleTemplatesHead,
            QStringLiteral(
                "      <Card class=\"surface-card\">\n"
                "        <RowLayout spacing=\"12\">\n"
                "          <Icon name=\"offline\" size=\"34\"/>\n"
                "          <ColumnLayout spacing=\"2\" fill=\"true\">\n"
                "            <Text class=\"hero-title\">VML &lt;head&gt; Lifecycle Templates &amp; Offline Cache</Text>\n"
                "            <Text class=\"hero-subtitle\">4-tier resolution (LiveHead -&gt; PersistedHead -&gt; AppBundled -&gt; BuiltIn) with local retry &amp; PWA cache hits.</Text>\n"
                "          </ColumnLayout>\n"
                "          <Badge id=\"lifecycle-status-badge\" variant=\"success\">ONLINE</Badge>\n"
                "        </RowLayout>\n"
                "      </Card>\n"
                "      <Card class=\"surface-card\">\n"
                "        <Text class=\"section-title\">Simulate Connectivity &amp; HTTP Faults</Text>\n"
                "        <Text id=\"lifecycle-detail-text\" class=\"label-muted\">Custom &lt;template name=\"disconnected\"&gt; and &lt;template name=\"error\"&gt; are registered and persisted from &lt;head&gt;.</Text>\n"
                "        <Flow spacing=\"10\">\n"
                "          <Button id=\"lc-go-online\" variant=\"success\">Go Online</Button>\n"
                "          <TonalButton id=\"lc-offline-hit\" variant=\"info\">Offline (Cache Hit)</TonalButton>\n"
                "          <TonalButton id=\"lc-offline-miss\" variant=\"warning\">Offline (Cache Miss)</TonalButton>\n"
                "          <Button id=\"lc-http-503\" variant=\"danger\">Simulate HTTP 503</Button>\n"
                "        </Flow>\n"
                "      </Card>"));
    }

    // 14. /resiliency
    if (path == u"/resiliency") {
        return wrapDocument(
            QStringLiteral("Resiliency & Diagnostics Lab"),
            {},
            QStringLiteral(
                "      <Card class=\"surface-card\">\n"
                "        <RowLayout spacing=\"12\">\n"
                "          <Icon name=\"shield\" size=\"34\" variant=\"success\"/>\n"
                "          <ColumnLayout spacing=\"2\" fill=\"true\">\n"
                "            <Text class=\"hero-title\">Fault Isolation &amp; Diagnostics Lab</Text>\n"
                "            <Text class=\"hero-subtitle\">Inject malformed tags, casing typos, and broken style modifiers live — Fyre Qt isolates every fault without crashing.</Text>\n"
                "          </ColumnLayout>\n"
                "          <Badge id=\"res-diag-badge\" variant=\"success\">0 DIAGNOSTICS</Badge>\n"
                "        </RowLayout>\n"
                "      </Card>\n"
                "      <Card class=\"surface-card\">\n"
                "        <Text class=\"section-title\">Fault Injection Controls</Text>\n"
                "        <Flow spacing=\"10\">\n"
                "          <TonalButton id=\"res-inject-unknown\" variant=\"warning\">Inject Unknown Tag</TonalButton>\n"
                "          <TonalButton id=\"res-inject-casing\" variant=\"warning\">Inject Casing Typo</TonalButton>\n"
                "          <TonalButton id=\"res-inject-modifier\" variant=\"danger\">Inject Broken Modifier</TonalButton>\n"
                "          <Button id=\"res-clear-faults\" variant=\"success\">Clear All Faults</Button>\n"
                "        </Flow>\n"
                "      </Card>\n"
                "      <Card class=\"surface-card\">\n"
                "        <Text class=\"section-title\">Sandbox Stage</Text>\n"
                "        <ColumnLayout id=\"res-sandbox\" spacing=\"8\">\n"
                "          <Text id=\"res-sandbox-placeholder\" class=\"label-muted\">Clean tree — click any injector above to test fault isolation.</Text>\n"
                "        </ColumnLayout>\n"
                "      </Card>\n"
                "      <Card class=\"surface-card\">\n"
                "        <Text class=\"section-title\">Live Diagnostics Log</Text>\n"
                "        <Code id=\"res-diag-log\">No diagnostics recorded.</Code>\n"
                "      </Card>"));
    }

    // 15. /benchmark
    if (path == u"/benchmark") {
        QString rows;
        for (int i = 0; i < 20; ++i) {
            rows += QStringLiteral(
                "        <Card class=\"surface-card\" style=\"padding(horizontal=12, vertical=8);\">\n"
                "          <RowLayout spacing=\"10\">\n"
                "            <Badge variant=\"neutral\">#%1</Badge>\n"
                "            <Text id=\"bench-row-%2\" fill=\"true\">Row %1 — idle (0 mutations)</Text>\n"
                "            <Badge variant=\"info\">NODE</Badge>\n"
                "          </RowLayout>\n"
                "        </Card>\n")
                        .arg(i + 1)
                        .arg(i);
        }

        return wrapDocument(
            QStringLiteral("200-Op RenderCommit Burst Benchmark"),
            {},
            QStringLiteral(
                "      <Card class=\"surface-card\">\n"
                "        <RowLayout spacing=\"12\">\n"
                "          <Icon name=\"sparkle\" size=\"34\"/>\n"
                "          <ColumnLayout spacing=\"2\" fill=\"true\">\n"
                "            <Text class=\"hero-title\">200-Op Live RenderCommit Burst</Text>\n"
                "            <Text class=\"hero-subtitle\">Dispatches 200 atomic SetText ops across 20 live rows and measures real p50 / p95 commit latency.</Text>\n"
                "          </ColumnLayout>\n"
                "          <Button id=\"bench-run-btn\">Run 200-Op Burst</Button>\n"
                "        </RowLayout>\n"
                "      </Card>\n"
                "      <GridLayout columns=\"3\" spacing=\"12\">\n"
                "        <Card class=\"elevated-card\">\n"
                "          <Text class=\"label-muted\">P50 COMMIT</Text>\n"
                "          <Text id=\"bench-p50\" class=\"kpi-small\">0.00 ms</Text>\n"
                "        </Card>\n"
                "        <Card class=\"elevated-card\">\n"
                "          <Text class=\"label-muted\">P95 COMMIT</Text>\n"
                "          <Text id=\"bench-p95\" class=\"kpi-small\">0.00 ms</Text>\n"
                "        </Card>\n"
                "        <Card class=\"surface-card\">\n"
                "          <Text class=\"label-muted\">TOTAL 200 OPS</Text>\n"
                "          <Text id=\"bench-total\" class=\"kpi-small\">0.00 ms</Text>\n"
                "        </Card>\n"
                "      </GridLayout>\n"
                "      <GridLayout columns=\"2\" spacing=\"8\">\n"
                "%1"
                "      </GridLayout>")
                .arg(rows));
    }

    // 16. /graphics
    if (path == u"/graphics") {
        return wrapDocument(
            QStringLiteral("Graphics, Shapes & SwiftUI-Parity Controls"),
            {},
            QStringLiteral(
                "      <Card class=\"surface-card\">\n"
                "        <RowLayout spacing=\"12\">\n"
                "          <Icon name=\"shapes\" size=\"34\" variant=\"accent\"/>\n"
                "          <ColumnLayout spacing=\"2\" fill=\"true\">\n"
                "            <Text class=\"hero-title\">Graphics, Vector Shapes &amp; Parity Controls</Text>\n"
                "            <Text class=\"hero-subtitle\">Context-specific Shape modifiers (fill, stroke, trim), ZStack, Gauge, AsyncImage slots, KeyframeAnimator, and desktop pickers.</Text>\n"
                "          </ColumnLayout>\n"
                "          <Badge variant=\"info\">ROUTE 16</Badge>\n"
                "        </RowLayout>\n"
                "      </Card>\n"
                "      <GridLayout columns=\"2\" spacing=\"12\">\n"
                "        <GroupBox title=\"Vector Shapes &amp; Trim\">\n"
                "          <Flow spacing=\"14\">\n"
                "            <RoundedRectangle cornerRadius=\"12\" width=\"96\" height=\"56\" style=\"fill('#7aa2f7');\"/>\n"
                "            <Circle size=\"58\" style=\"trim(from: 0.0, to: 0.78); stroke('#9ece6a', lineWidth: 5);\"/>\n"
                "            <Capsule width=\"104\" height=\"38\" style=\"fill('#bb9af7'); stroke(primary, lineWidth: 2);\"/>\n"
                "            <Ellipse width=\"92\" height=\"52\" style=\"fill('#7dcfff');\"/>\n"
                "          </Flow>\n"
                "        </GroupBox>\n"
                "        <GroupBox title=\"ZStack, Gauge &amp; KeyframeAnimator\">\n"
                "          <RowLayout spacing=\"16\">\n"
                "            <ZStack alignment=\"center\">\n"
                "              <Circle size=\"70\" style=\"fill('#222b49'); stroke('#7aa2f7', lineWidth: 3);\"/>\n"
                "              <Badge variant=\"accent\">Z-TOP</Badge>\n"
                "            </ZStack>\n"
                "            <Gauge value=\"78\" min=\"0\" max=\"100\" gaugeStyle=\"circular\" label=\"GPU\"/>\n"
                "            <KeyframeAnimator running=\"false\" duration=\"1200\">KF</KeyframeAnimator>\n"
                "          </RowLayout>\n"
                "          <Gauge value=\"64\" min=\"0\" max=\"100\" label=\"Memory Budget\"/>\n"
                "        </GroupBox>\n"
                "      </GridLayout>\n"
                "      <GridLayout columns=\"2\" spacing=\"12\">\n"
                "        <GroupBox title=\"AsyncImage Phase Slots\">\n"
                "          <RowLayout spacing=\"12\">\n"
                "            <AsyncImage url=\"image://fyre/aurora\" width=\"170\" height=\"92\">\n"
                "              <Text template=\"phase.empty\">Loading...</Text>\n"
                "              <Badge template=\"phase.failure\" variant=\"danger\">Failed</Badge>\n"
                "            </AsyncImage>\n"
                "            <AsyncImage url=\"image://fyre/broken\" width=\"170\" height=\"92\">\n"
                "              <Badge template=\"phase.failure\" variant=\"danger\">Phase Failure Slot</Badge>\n"
                "            </AsyncImage>\n"
                "          </RowLayout>\n"
                "        </GroupBox>\n"
                "        <GroupBox title=\"Desktop Pickers &amp; Steppers\">\n"
                "          <LabeledContent label=\"Renderer\"><Picker id=\"gfx-picker\" options=\"Vulkan,Metal,OpenGL,Software\" selection=\"Metal\"/></LabeledContent>\n"
                "          <LabeledContent label=\"Release Date\"><DatePicker id=\"gfx-date\" value=\"2026-12-13\"/></LabeledContent>\n"
                "          <LabeledContent label=\"Accent Swatch\"><ColorPicker id=\"gfx-color\" value=\"#7aa2f7\"/></LabeledContent>\n"
                "          <LabeledContent label=\"Workers\"><Stepper id=\"gfx-stepper\" value=\"4\" min=\"1\" max=\"16\" step=\"1\"/></LabeledContent>\n"
                "          <Code id=\"gfx-controls-echo\">renderer=Metal | date=2026-12-13 | swatch=#7aa2f7 | workers=4</Code>\n"
                "        </GroupBox>\n"
                "      </GridLayout>\n"
                "      <HSplitView height=\"150\">\n"
                "        <DisclosureGroup title=\"Inspector Metadata\" isExpanded=\"true\">\n"
                "          <LabeledContent label=\"Dialect\" value=\"text/qt+vml\"/>\n"
                "          <LabeledContent label=\"Stylesheet\" value=\"text/qt+vss\"/>\n"
                "        </DisclosureGroup>\n"
                "        <ContentUnavailableView icon=\"shapes\" title=\"Select a Vector Layer\" description=\"Choose any primitive on the left to inspect its geometry snapshot.\"/>\n"
                "      </HSplitView>"));
    }

    return {};
}

} // namespace fyre::showcase
