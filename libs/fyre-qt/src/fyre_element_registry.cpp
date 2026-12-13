#include "fyre/qt/fyre_element_registry.h"

#include "fyre/qt/fyre_diagnostics.h"

#include <QJsonDocument>
#include <QJsonObject>
#include <QMutexLocker>

namespace fyre::qt {

using fyre::bridge::ControlStateSchema;
using fyre::bridge::DiagnosticSeverity;
using fyre::bridge::DialectCapabilities;
using fyre::bridge::DialectManifest;
using fyre::bridge::ElementDefinitionSpec;
using fyre::bridge::NodeId;
using fyre::bridge::TabId;

namespace {

ElementDefinitionSpec makeSpec(
    const QString& tagName,
    const QString& ariaRole,
    QStringList observedAttrs = {},
    bool formAssoc = false,
    ControlStateSchema schema = ControlStateSchema::None,
    QStringList templateSlots = {},
    bool contextMods = false,
    QStringList events = {}) {
    ElementDefinitionSpec s;
    s.tagName = tagName;
    s.observedAttributes = std::move(observedAttrs);
    s.formAssociated = formAssoc;
    s.controlStateSchema = schema;
    s.defaultAriaRole = ariaRole;
    s.templateSlots = std::move(templateSlots);
    s.contextSpecificModifiers = contextMods;
    s.dispatchedEvents = std::move(events);
    return s;
}

bool isValidTagName(QStringView name) {
    if (name.isEmpty()) {
        return false;
    }
    const QChar first = name.front();
    if (!first.isLetter() && first != u'_') {
        return false;
    }
    for (QChar ch : name) {
        if (!ch.isLetterOrNumber() && ch != u'_' && ch != u'-') {
            return false;
        }
    }
    return true;
}

} // namespace

FyreElementRegistry::FyreElementRegistry() {
    registerBuiltIns();
}

FyreElementRegistry& FyreElementRegistry::shared() {
    static FyreElementRegistry instance;
    return instance;
}

void FyreElementRegistry::registerBuiltIn(
    const QString& tagName,
    const QString& builtInKind,
    bool isBlockElement,
    bool isTextWrapping,
    ElementModifierCategory modifierCategory,
    ElementDefinitionSpec spec,
    bool isEnvelopeTag) {
    spec.tagName = tagName;
    ElementDescriptor desc;
    desc.tagName = tagName;
    desc.builtInKind = builtInKind;
    desc.isBlockElement = isBlockElement;
    desc.isTextWrapping = isTextWrapping;
    desc.isEnvelopeTag = isEnvelopeTag;
    desc.modifierCategory = modifierCategory;
    desc.spec = std::move(spec);
    m_elementsByExactTag.insert(tagName, std::move(desc));
    m_lowerToCanonicalTag.insert(tagName.toLower(), tagName);
}

void FyreElementRegistry::registerBuiltIns() {
    // Structural VML document wrappers (excluded from DialectManifest elements)
    registerBuiltIn(QStringLiteral("body"), QStringLiteral("column"), true, false, ElementModifierCategory::Generic,
        makeSpec(QStringLiteral("body"), QStringLiteral("document")), true);
    registerBuiltIn(QStringLiteral("vml"), QStringLiteral("column"), true, false, ElementModifierCategory::Generic,
        makeSpec(QStringLiteral("vml"), QStringLiteral("document")), true);

    // Core layouts & containers
    registerBuiltIn(QStringLiteral("ColumnLayout"), QStringLiteral("column"), true, false, ElementModifierCategory::Generic,
        makeSpec(QStringLiteral("ColumnLayout"), QStringLiteral("group"), {QStringLiteral("spacing"), QStringLiteral("alignment")}));
    registerBuiltIn(QStringLiteral("VStack"), QStringLiteral("column"), true, false, ElementModifierCategory::Generic,
        makeSpec(QStringLiteral("VStack"), QStringLiteral("group"), {QStringLiteral("spacing"), QStringLiteral("alignment")}));
    registerBuiltIn(QStringLiteral("LazyVStack"), QStringLiteral("column"), true, false, ElementModifierCategory::Generic,
        makeSpec(QStringLiteral("LazyVStack"), QStringLiteral("group"), {QStringLiteral("spacing"), QStringLiteral("alignment")}));
    registerBuiltIn(QStringLiteral("RowLayout"), QStringLiteral("row"), true, false, ElementModifierCategory::Generic,
        makeSpec(QStringLiteral("RowLayout"), QStringLiteral("group"), {QStringLiteral("spacing"), QStringLiteral("alignment")}));
    registerBuiltIn(QStringLiteral("HStack"), QStringLiteral("row"), true, false, ElementModifierCategory::Generic,
        makeSpec(QStringLiteral("HStack"), QStringLiteral("group"), {QStringLiteral("spacing"), QStringLiteral("alignment")}));
    registerBuiltIn(QStringLiteral("LazyHStack"), QStringLiteral("row"), true, false, ElementModifierCategory::Generic,
        makeSpec(QStringLiteral("LazyHStack"), QStringLiteral("group"), {QStringLiteral("spacing"), QStringLiteral("alignment")}));
    registerBuiltIn(QStringLiteral("ZStack"), QStringLiteral("zstack"), true, false, ElementModifierCategory::Generic,
        makeSpec(QStringLiteral("ZStack"), QStringLiteral("group"), {QStringLiteral("alignment")}));
    registerBuiltIn(QStringLiteral("GridLayout"), QStringLiteral("grid"), true, false, ElementModifierCategory::Generic,
        makeSpec(QStringLiteral("GridLayout"), QStringLiteral("grid"), {QStringLiteral("columns"), QStringLiteral("rowSpacing"), QStringLiteral("columnSpacing")}));
    registerBuiltIn(QStringLiteral("LazyVGrid"), QStringLiteral("grid"), true, false, ElementModifierCategory::Generic,
        makeSpec(QStringLiteral("LazyVGrid"), QStringLiteral("grid"), {QStringLiteral("columns"), QStringLiteral("spacing")}));
    registerBuiltIn(QStringLiteral("LazyHGrid"), QStringLiteral("grid"), true, false, ElementModifierCategory::Generic,
        makeSpec(QStringLiteral("LazyHGrid"), QStringLiteral("grid"), {QStringLiteral("rows"), QStringLiteral("columns"), QStringLiteral("spacing")}));
    registerBuiltIn(QStringLiteral("Flow"), QStringLiteral("flow"), true, false, ElementModifierCategory::Generic,
        makeSpec(QStringLiteral("Flow"), QStringLiteral("group"), {QStringLiteral("spacing")}));
    registerBuiltIn(QStringLiteral("ScrollView"), QStringLiteral("scrollView"), true, false, ElementModifierCategory::Generic,
        makeSpec(QStringLiteral("ScrollView"), QStringLiteral("region"), {QStringLiteral("height"), QStringLiteral("axes")}));
    registerBuiltIn(QStringLiteral("Spacer"), QStringLiteral("spacer"), false, false, ElementModifierCategory::Generic,
        makeSpec(QStringLiteral("Spacer"), QStringLiteral("presentation"), {QStringLiteral("size")}));
    registerBuiltIn(QStringLiteral("Divider"), QStringLiteral("divider"), true, false, ElementModifierCategory::Generic,
        makeSpec(QStringLiteral("Divider"), QStringLiteral("separator"), {QStringLiteral("orientation")}));

    // Surface cards & groups
    registerBuiltIn(QStringLiteral("Card"), QStringLiteral("card"), true, false, ElementModifierCategory::Generic,
        makeSpec(QStringLiteral("Card"), QStringLiteral("region")));
    registerBuiltIn(QStringLiteral("ElevatedCard"), QStringLiteral("card"), true, false, ElementModifierCategory::Generic,
        makeSpec(QStringLiteral("ElevatedCard"), QStringLiteral("region")));
    registerBuiltIn(QStringLiteral("OutlinedCard"), QStringLiteral("card"), true, false, ElementModifierCategory::Generic,
        makeSpec(QStringLiteral("OutlinedCard"), QStringLiteral("region")));
    registerBuiltIn(QStringLiteral("Surface"), QStringLiteral("card"), true, false, ElementModifierCategory::Generic,
        makeSpec(QStringLiteral("Surface"), QStringLiteral("region")));
    registerBuiltIn(QStringLiteral("Frame"), QStringLiteral("card"), true, false, ElementModifierCategory::Generic,
        makeSpec(QStringLiteral("Frame"), QStringLiteral("region")));
    registerBuiltIn(QStringLiteral("Box"), QStringLiteral("card"), true, false, ElementModifierCategory::Generic,
        makeSpec(QStringLiteral("Box"), QStringLiteral("group")));
    registerBuiltIn(QStringLiteral("Group"), QStringLiteral("column"), true, false, ElementModifierCategory::Generic,
        makeSpec(QStringLiteral("Group"), QStringLiteral("group")));
    registerBuiltIn(QStringLiteral("GroupBox"), QStringLiteral("groupBox"), true, false, ElementModifierCategory::Generic,
        makeSpec(QStringLiteral("GroupBox"), QStringLiteral("group"), {QStringLiteral("title"), QStringLiteral("label")}, false, ControlStateSchema::None, {QStringLiteral("label")}));
    registerBuiltIn(QStringLiteral("DisclosureGroup"), QStringLiteral("disclosureGroup"), true, false, ElementModifierCategory::Generic,
        makeSpec(QStringLiteral("DisclosureGroup"), QStringLiteral("button"), {QStringLiteral("title"), QStringLiteral("isExpanded"), QStringLiteral("expanded")}, false, ControlStateSchema::Checked, {QStringLiteral("label")}, false, {QStringLiteral("change")}));
    registerBuiltIn(QStringLiteral("Form"), QStringLiteral("form"), true, false, ElementModifierCategory::Generic,
        makeSpec(QStringLiteral("Form"), QStringLiteral("form")));
    registerBuiltIn(QStringLiteral("Section"), QStringLiteral("section"), true, false, ElementModifierCategory::Generic,
        makeSpec(QStringLiteral("Section"), QStringLiteral("region"), {QStringLiteral("header"), QStringLiteral("footer")}, false, ControlStateSchema::None, {QStringLiteral("header"), QStringLiteral("footer")}));
    registerBuiltIn(QStringLiteral("List"), QStringLiteral("list"), true, false, ElementModifierCategory::Generic,
        makeSpec(QStringLiteral("List"), QStringLiteral("list")));
    registerBuiltIn(QStringLiteral("Table"), QStringLiteral("table"), true, false, ElementModifierCategory::Generic,
        makeSpec(QStringLiteral("Table"), QStringLiteral("table"), {QStringLiteral("columns"), QStringLiteral("headers")}));
    registerBuiltIn(QStringLiteral("LabeledContent"), QStringLiteral("labeledContent"), true, false, ElementModifierCategory::Generic,
        makeSpec(QStringLiteral("LabeledContent"), QStringLiteral("group"), {QStringLiteral("label"), QStringLiteral("value")}, false, ControlStateSchema::None, {QStringLiteral("label")}));
    registerBuiltIn(QStringLiteral("HSplitView"), QStringLiteral("hSplitView"), true, false, ElementModifierCategory::Generic,
        makeSpec(QStringLiteral("HSplitView"), QStringLiteral("group")));
    registerBuiltIn(QStringLiteral("VSplitView"), QStringLiteral("vSplitView"), true, false, ElementModifierCategory::Generic,
        makeSpec(QStringLiteral("VSplitView"), QStringLiteral("group")));
    registerBuiltIn(QStringLiteral("ContentUnavailableView"), QStringLiteral("contentUnavailable"), true, false, ElementModifierCategory::Generic,
        makeSpec(QStringLiteral("ContentUnavailableView"), QStringLiteral("status"), {QStringLiteral("title"), QStringLiteral("description"), QStringLiteral("icon"), QStringLiteral("systemImage")}, false, ControlStateSchema::None, {QStringLiteral("label"), QStringLiteral("description"), QStringLiteral("actions")}));

    // Shapes (VSS §11 context-specific modifiers!)
    registerBuiltIn(QStringLiteral("Rectangle"), QStringLiteral("shape"), true, false, ElementModifierCategory::Shape,
        makeSpec(QStringLiteral("Rectangle"), QStringLiteral("img"), {QStringLiteral("width"), QStringLiteral("height")}, false, ControlStateSchema::None, {}, true));
    registerBuiltIn(QStringLiteral("RoundedRectangle"), QStringLiteral("shape"), false, false, ElementModifierCategory::Shape,
        makeSpec(QStringLiteral("RoundedRectangle"), QStringLiteral("img"), {QStringLiteral("cornerRadius"), QStringLiteral("width"), QStringLiteral("height")}, false, ControlStateSchema::None, {}, true));
    registerBuiltIn(QStringLiteral("Circle"), QStringLiteral("shape"), false, false, ElementModifierCategory::Shape,
        makeSpec(QStringLiteral("Circle"), QStringLiteral("img"), {QStringLiteral("size"), QStringLiteral("width"), QStringLiteral("height")}, false, ControlStateSchema::None, {}, true));
    registerBuiltIn(QStringLiteral("Capsule"), QStringLiteral("shape"), false, false, ElementModifierCategory::Shape,
        makeSpec(QStringLiteral("Capsule"), QStringLiteral("img"), {QStringLiteral("width"), QStringLiteral("height")}, false, ControlStateSchema::None, {}, true));
    registerBuiltIn(QStringLiteral("Ellipse"), QStringLiteral("shape"), false, false, ElementModifierCategory::Shape,
        makeSpec(QStringLiteral("Ellipse"), QStringLiteral("img"), {QStringLiteral("width"), QStringLiteral("height")}, false, ControlStateSchema::None, {}, true));

    // Text & typography (VSS §11 context-specific modifiers!)
    registerBuiltIn(QStringLiteral("Text"), QStringLiteral("text"), false, true, ElementModifierCategory::Text,
        makeSpec(QStringLiteral("Text"), QStringLiteral("text"), {QStringLiteral("text"), QStringLiteral("format"), QStringLiteral("currency"), QStringLiteral("context")}, false, ControlStateSchema::None, {}, true));
    registerBuiltIn(QStringLiteral("Label"), QStringLiteral("text"), false, true, ElementModifierCategory::Text,
        makeSpec(QStringLiteral("Label"), QStringLiteral("text"), {QStringLiteral("text"), QStringLiteral("title"), QStringLiteral("icon"), QStringLiteral("systemImage")}, false, ControlStateSchema::None, {}, true));
    registerBuiltIn(QStringLiteral("Markdown"), QStringLiteral("markdown"), true, true, ElementModifierCategory::Text,
        makeSpec(QStringLiteral("Markdown"), QStringLiteral("document"), {QStringLiteral("text")}, false, ControlStateSchema::None, {}, true));
    registerBuiltIn(QStringLiteral("Badge"), QStringLiteral("badge"), false, false, ElementModifierCategory::Generic,
        makeSpec(QStringLiteral("Badge"), QStringLiteral("status"), {QStringLiteral("text"), QStringLiteral("variant")}));
    registerBuiltIn(QStringLiteral("Tag"), QStringLiteral("badge"), false, false, ElementModifierCategory::Generic,
        makeSpec(QStringLiteral("Tag"), QStringLiteral("status"), {QStringLiteral("text"), QStringLiteral("variant")}));
    registerBuiltIn(QStringLiteral("Code"), QStringLiteral("code"), true, false, ElementModifierCategory::Text,
        makeSpec(QStringLiteral("Code"), QStringLiteral("code"), {QStringLiteral("text")}, false, ControlStateSchema::None, {}, true));

    // Controls
    registerBuiltIn(QStringLiteral("Button"), QStringLiteral("button"), false, false, ElementModifierCategory::Generic,
        makeSpec(QStringLiteral("Button"), QStringLiteral("button"), {QStringLiteral("text"), QStringLiteral("variant"), QStringLiteral("disabled"), QStringLiteral("action")}, false, ControlStateSchema::None, {QStringLiteral("label")}, false, {QStringLiteral("click"), QStringLiteral("activate")}));
    registerBuiltIn(QStringLiteral("TonalButton"), QStringLiteral("button"), false, false, ElementModifierCategory::Generic,
        makeSpec(QStringLiteral("TonalButton"), QStringLiteral("button"), {QStringLiteral("text"), QStringLiteral("variant"), QStringLiteral("disabled")}, false, ControlStateSchema::None, {}, false, {QStringLiteral("click")}));
    registerBuiltIn(QStringLiteral("OutlinedButton"), QStringLiteral("button"), false, false, ElementModifierCategory::Generic,
        makeSpec(QStringLiteral("OutlinedButton"), QStringLiteral("button"), {QStringLiteral("text"), QStringLiteral("variant"), QStringLiteral("disabled")}, false, ControlStateSchema::None, {}, false, {QStringLiteral("click")}));
    registerBuiltIn(QStringLiteral("TextButton"), QStringLiteral("button"), false, false, ElementModifierCategory::Generic,
        makeSpec(QStringLiteral("TextButton"), QStringLiteral("button"), {QStringLiteral("text"), QStringLiteral("variant"), QStringLiteral("disabled")}, false, ControlStateSchema::None, {}, false, {QStringLiteral("click")}));
    registerBuiltIn(QStringLiteral("IconButton"), QStringLiteral("button"), false, false, ElementModifierCategory::Generic,
        makeSpec(QStringLiteral("IconButton"), QStringLiteral("button"), {QStringLiteral("icon"), QStringLiteral("variant"), QStringLiteral("disabled")}, false, ControlStateSchema::None, {}, false, {QStringLiteral("click")}));
    registerBuiltIn(QStringLiteral("TextField"), QStringLiteral("textField"), true, false, ElementModifierCategory::Generic,
        makeSpec(QStringLiteral("TextField"), QStringLiteral("textbox"), {QStringLiteral("value"), QStringLiteral("text"), QStringLiteral("placeholder"), QStringLiteral("disabled")}, true, ControlStateSchema::Text, {}, false, {QStringLiteral("input"), QStringLiteral("change"), QStringLiteral("submit")}));
    registerBuiltIn(QStringLiteral("PasswordField"), QStringLiteral("textField"), true, false, ElementModifierCategory::Generic,
        makeSpec(QStringLiteral("PasswordField"), QStringLiteral("textbox"), {QStringLiteral("value"), QStringLiteral("placeholder"), QStringLiteral("disabled")}, true, ControlStateSchema::Text, {}, false, {QStringLiteral("input"), QStringLiteral("change")}));
    registerBuiltIn(QStringLiteral("TextArea"), QStringLiteral("textArea"), true, false, ElementModifierCategory::Generic,
        makeSpec(QStringLiteral("TextArea"), QStringLiteral("textbox"), {QStringLiteral("value"), QStringLiteral("placeholder"), QStringLiteral("height")}, true, ControlStateSchema::Text, {}, false, {QStringLiteral("input"), QStringLiteral("change")}));
    registerBuiltIn(QStringLiteral("Switch"), QStringLiteral("switch"), false, false, ElementModifierCategory::Generic,
        makeSpec(QStringLiteral("Switch"), QStringLiteral("switch"), {QStringLiteral("checked"), QStringLiteral("isOn"), QStringLiteral("disabled")}, true, ControlStateSchema::Checked, {}, false, {QStringLiteral("change")}));
    registerBuiltIn(QStringLiteral("CheckBox"), QStringLiteral("checkBox"), false, false, ElementModifierCategory::Generic,
        makeSpec(QStringLiteral("CheckBox"), QStringLiteral("checkbox"), {QStringLiteral("checked"), QStringLiteral("disabled")}, true, ControlStateSchema::Checked, {}, false, {QStringLiteral("change")}));
    registerBuiltIn(QStringLiteral("RadioButton"), QStringLiteral("radioButton"), false, false, ElementModifierCategory::Generic,
        makeSpec(QStringLiteral("RadioButton"), QStringLiteral("radio"), {QStringLiteral("checked"), QStringLiteral("disabled")}, true, ControlStateSchema::Checked, {}, false, {QStringLiteral("change")}));
    registerBuiltIn(QStringLiteral("Slider"), QStringLiteral("slider"), true, false, ElementModifierCategory::Generic,
        makeSpec(QStringLiteral("Slider"), QStringLiteral("slider"), {QStringLiteral("value"), QStringLiteral("from"), QStringLiteral("to"), QStringLiteral("min"), QStringLiteral("max"), QStringLiteral("step"), QStringLiteral("stepSize")}, true, ControlStateSchema::Numeric, {}, false, {QStringLiteral("input"), QStringLiteral("change")}));
    registerBuiltIn(QStringLiteral("SpinBox"), QStringLiteral("spinBox"), false, false, ElementModifierCategory::Generic,
        makeSpec(QStringLiteral("SpinBox"), QStringLiteral("spinbutton"), {QStringLiteral("value"), QStringLiteral("from"), QStringLiteral("to"), QStringLiteral("stepSize")}, true, ControlStateSchema::Numeric, {}, false, {QStringLiteral("change")}));
    registerBuiltIn(QStringLiteral("Stepper"), QStringLiteral("spinBox"), false, false, ElementModifierCategory::Generic,
        makeSpec(QStringLiteral("Stepper"), QStringLiteral("spinbutton"), {QStringLiteral("value"), QStringLiteral("min"), QStringLiteral("max"), QStringLiteral("step"), QStringLiteral("label")}, true, ControlStateSchema::Numeric, {}, false, {QStringLiteral("change")}));
    registerBuiltIn(QStringLiteral("Picker"), QStringLiteral("picker"), false, false, ElementModifierCategory::Generic,
        makeSpec(QStringLiteral("Picker"), QStringLiteral("combobox"), {QStringLiteral("selection"), QStringLiteral("value"), QStringLiteral("options"), QStringLiteral("label")}, true, ControlStateSchema::Selection, {QStringLiteral("label")}, false, {QStringLiteral("change")}));
    registerBuiltIn(QStringLiteral("ComboBox"), QStringLiteral("picker"), false, false, ElementModifierCategory::Generic,
        makeSpec(QStringLiteral("ComboBox"), QStringLiteral("combobox"), {QStringLiteral("selection"), QStringLiteral("value"), QStringLiteral("options"), QStringLiteral("label")}, true, ControlStateSchema::Selection, {}, false, {QStringLiteral("change")}));
    registerBuiltIn(QStringLiteral("Menu"), QStringLiteral("menu"), false, false, ElementModifierCategory::Generic,
        makeSpec(QStringLiteral("Menu"), QStringLiteral("menu"), {QStringLiteral("title"), QStringLiteral("label")}, false, ControlStateSchema::None, {QStringLiteral("label")}, false, {QStringLiteral("click")}));
    registerBuiltIn(QStringLiteral("DatePicker"), QStringLiteral("datePicker"), false, false, ElementModifierCategory::Generic,
        makeSpec(QStringLiteral("DatePicker"), QStringLiteral("textbox"), {QStringLiteral("value"), QStringLiteral("selection"), QStringLiteral("label")}, true, ControlStateSchema::Date, {}, false, {QStringLiteral("change")}));
    registerBuiltIn(QStringLiteral("ColorPicker"), QStringLiteral("colorPicker"), false, false, ElementModifierCategory::Generic,
        makeSpec(QStringLiteral("ColorPicker"), QStringLiteral("button"), {QStringLiteral("value"), QStringLiteral("selection"), QStringLiteral("label")}, true, ControlStateSchema::Color, {}, false, {QStringLiteral("change")}));
    registerBuiltIn(QStringLiteral("Gauge"), QStringLiteral("gauge"), true, false, ElementModifierCategory::Generic,
        makeSpec(QStringLiteral("Gauge"), QStringLiteral("meter"), {QStringLiteral("value"), QStringLiteral("min"), QStringLiteral("max"), QStringLiteral("label"), QStringLiteral("gaugeStyle")}, false, ControlStateSchema::Numeric, {QStringLiteral("label"), QStringLiteral("currentValueLabel")}));
    registerBuiltIn(QStringLiteral("TabBar"), QStringLiteral("tabBar"), true, false, ElementModifierCategory::Generic,
        makeSpec(QStringLiteral("TabBar"), QStringLiteral("tablist")));
    registerBuiltIn(QStringLiteral("TabButton"), QStringLiteral("tabButton"), false, false, ElementModifierCategory::Generic,
        makeSpec(QStringLiteral("TabButton"), QStringLiteral("tab"), {QStringLiteral("checked"), QStringLiteral("selected"), QStringLiteral("text")}, false, ControlStateSchema::Checked, {}, false, {QStringLiteral("click")}));
    registerBuiltIn(QStringLiteral("TabView"), QStringLiteral("tabView"), true, false, ElementModifierCategory::Generic,
        makeSpec(QStringLiteral("TabView"), QStringLiteral("tablist"), {QStringLiteral("selection"), QStringLiteral("currentIndex")}, false, ControlStateSchema::Selection, {}, false, {QStringLiteral("change")}));
    registerBuiltIn(QStringLiteral("ProgressBar"), QStringLiteral("progressBar"), true, false, ElementModifierCategory::Generic,
        makeSpec(QStringLiteral("ProgressBar"), QStringLiteral("progressbar"), {QStringLiteral("value"), QStringLiteral("from"), QStringLiteral("to"), QStringLiteral("indeterminate")}));
    registerBuiltIn(QStringLiteral("BusyIndicator"), QStringLiteral("busyIndicator"), false, false, ElementModifierCategory::Generic,
        makeSpec(QStringLiteral("BusyIndicator"), QStringLiteral("progressbar"), {QStringLiteral("running"), QStringLiteral("size")}));

    // Media, fonts & animations (Image & AsyncImage have contextSpecificModifiers = true)
    registerBuiltIn(QStringLiteral("Image"), QStringLiteral("image"), false, false, ElementModifierCategory::Image,
        makeSpec(QStringLiteral("Image"), QStringLiteral("img"), {QStringLiteral("source"), QStringLiteral("src"), QStringLiteral("width"), QStringLiteral("height"), QStringLiteral("alt")}, false, ControlStateSchema::None, {}, true));
    registerBuiltIn(QStringLiteral("AsyncImage"), QStringLiteral("asyncImage"), false, false, ElementModifierCategory::Image,
        makeSpec(QStringLiteral("AsyncImage"), QStringLiteral("img"), {QStringLiteral("url"), QStringLiteral("source"), QStringLiteral("src"), QStringLiteral("width"), QStringLiteral("height")}, false, ControlStateSchema::None, {QStringLiteral("phase.empty"), QStringLiteral("phase.success"), QStringLiteral("phase.failure")}, true, {QStringLiteral("load"), QStringLiteral("error")}));
    registerBuiltIn(QStringLiteral("Icon"), QStringLiteral("icon"), false, false, ElementModifierCategory::Generic,
        makeSpec(QStringLiteral("Icon"), QStringLiteral("img"), {QStringLiteral("name"), QStringLiteral("size"), QStringLiteral("variant")}));
    registerBuiltIn(QStringLiteral("FontFace"), QStringLiteral("fontFace"), false, false, ElementModifierCategory::Generic,
        makeSpec(QStringLiteral("FontFace"), QStringLiteral("none"), {QStringLiteral("family"), QStringLiteral("src"), QStringLiteral("weight"), QStringLiteral("style"), QStringLiteral("display")}, false, ControlStateSchema::None, {}, false, {QStringLiteral("load"), QStringLiteral("error")}));
    registerBuiltIn(QStringLiteral("AnimatedBox"), QStringLiteral("animatedBox"), true, false, ElementModifierCategory::Generic,
        makeSpec(QStringLiteral("AnimatedBox"), QStringLiteral("group"), {QStringLiteral("offsetX"), QStringLiteral("targetScale"), QStringLiteral("targetRotation"), QStringLiteral("targetOpacity"), QStringLiteral("curve"), QStringLiteral("duration")}));
    registerBuiltIn(QStringLiteral("PhaseAnimator"), QStringLiteral("phaseAnimator"), false, false, ElementModifierCategory::Generic,
        makeSpec(QStringLiteral("PhaseAnimator"), QStringLiteral("group"), {QStringLiteral("running")}));
    registerBuiltIn(QStringLiteral("KeyframeAnimator"), QStringLiteral("keyframeAnimator"), false, false, ElementModifierCategory::Generic,
        makeSpec(QStringLiteral("KeyframeAnimator"), QStringLiteral("group"), {QStringLiteral("running"), QStringLiteral("duration"), QStringLiteral("keyframes")}));
    registerBuiltIn(QStringLiteral("AnimatedCounter"), QStringLiteral("animatedCounter"), false, false, ElementModifierCategory::Generic,
        makeSpec(QStringLiteral("AnimatedCounter"), QStringLiteral("status"), {QStringLiteral("value"), QStringLiteral("prefix"), QStringLiteral("suffix")}));
    registerBuiltIn(QStringLiteral("AnimatedVisibility"), QStringLiteral("animatedVisibility"), true, false, ElementModifierCategory::Generic,
        makeSpec(QStringLiteral("AnimatedVisibility"), QStringLiteral("region"), {QStringLiteral("shown"), QStringLiteral("expanded")}));

    // Navigation & overlays (PascalCase Link & fixed Dialog!)
    registerBuiltIn(QStringLiteral("Link"), QStringLiteral("link"), false, false, ElementModifierCategory::Generic,
        makeSpec(QStringLiteral("Link"), QStringLiteral("link"), {QStringLiteral("href"), QStringLiteral("destination"), QStringLiteral("text")}, false, ControlStateSchema::None, {}, false, {QStringLiteral("click")}));
    registerBuiltIn(QStringLiteral("NavigationLink"), QStringLiteral("link"), false, false, ElementModifierCategory::Generic,
        makeSpec(QStringLiteral("NavigationLink"), QStringLiteral("link"), {QStringLiteral("href"), QStringLiteral("destination"), QStringLiteral("value"), QStringLiteral("text")}, false, ControlStateSchema::None, {QStringLiteral("label"), QStringLiteral("destination")}, false, {QStringLiteral("click")}));
    registerBuiltIn(QStringLiteral("NavigationStack"), QStringLiteral("navigationStack"), true, false, ElementModifierCategory::Generic,
        makeSpec(QStringLiteral("NavigationStack"), QStringLiteral("navigation")));
    registerBuiltIn(QStringLiteral("NavigationSplitView"), QStringLiteral("hSplitView"), true, false, ElementModifierCategory::Generic,
        makeSpec(QStringLiteral("NavigationSplitView"), QStringLiteral("navigation"), {}, false, ControlStateSchema::None, {QStringLiteral("sidebar"), QStringLiteral("content"), QStringLiteral("detail")}));
    registerBuiltIn(QStringLiteral("Modal"), QStringLiteral("modal"), false, false, ElementModifierCategory::Generic,
        makeSpec(QStringLiteral("Modal"), QStringLiteral("dialog"), {QStringLiteral("open"), QStringLiteral("title")}, false, ControlStateSchema::None, {}, false, {QStringLiteral("close")}));
    registerBuiltIn(QStringLiteral("Sheet"), QStringLiteral("modal"), false, false, ElementModifierCategory::Generic,
        makeSpec(QStringLiteral("Sheet"), QStringLiteral("dialog"), {QStringLiteral("open"), QStringLiteral("title")}, false, ControlStateSchema::None, {}, false, {QStringLiteral("close")}));
    registerBuiltIn(QStringLiteral("Dialog"), QStringLiteral("modal"), false, false, ElementModifierCategory::Generic,
        makeSpec(QStringLiteral("Dialog"), QStringLiteral("dialog"), {QStringLiteral("open"), QStringLiteral("title")}, false, ControlStateSchema::None, {QStringLiteral("actions")}, false, {QStringLiteral("close")}));
}

bool FyreElementRegistry::registerView(
    const QString& tagName,
    const QUrl& qmlUrl,
    ElementDefinitionSpec spec,
    bool isBlockElement) {
    const QString trimmed = tagName.trimmed();
    if (!isValidTagName(trimmed) || !qmlUrl.isValid() || qmlUrl.isEmpty()) {
        FyreDiagnostics::shared().emitDiagnostic(
            DiagnosticSeverity::Warning,
            DiagnosticCodes::kInvalidTagRegistration,
            QStringLiteral("Rejected invalid custom element registration '%1' (url='%2').")
                .arg(tagName, qmlUrl.toString()));
        return false;
    }

    bool duplicate = false;
    {
        QMutexLocker locker(&m_mutex);
        duplicate = m_elementsByExactTag.contains(trimmed);
        spec.tagName = trimmed;
        ElementDescriptor desc;
        desc.tagName = trimmed;
        desc.qmlUrl = qmlUrl;
        desc.builtInKind = QStringLiteral("custom");
        desc.isBlockElement = isBlockElement;
        desc.isTextWrapping = false;
        desc.isEnvelopeTag = false;
        desc.modifierCategory = spec.contextSpecificModifiers
            ? ElementModifierCategory::Text
            : ElementModifierCategory::Generic;
        desc.spec = std::move(spec);
        m_elementsByExactTag.insert(trimmed, std::move(desc));
        m_lowerToCanonicalTag.insert(trimmed.toLower(), trimmed);
    }

    if (duplicate) {
        FyreDiagnostics::shared().emitDiagnostic(
            DiagnosticSeverity::Warning,
            DiagnosticCodes::kInvalidTagRegistration,
            QStringLiteral("Custom element '<%1>' replaced an existing registration.").arg(trimmed));
    }

    notifyChanged();
    return true;
}

bool FyreElementRegistry::unregisterView(const QString& tagName) {
    bool removed = false;
    {
        QMutexLocker locker(&m_mutex);
        const QString trimmed = tagName.trimmed();
        if (const auto it = m_elementsByExactTag.find(trimmed); it != m_elementsByExactTag.end()) {
            m_elementsByExactTag.erase(it);
            m_lowerToCanonicalTag.remove(trimmed.toLower());
            removed = true;
        }
    }
    if (removed) {
        notifyChanged();
    }
    return removed;
}

bool FyreElementRegistry::registerFunction(const QString& name, NativeFunctionHandler handler) {
    const QString trimmed = name.trimmed();
    if (trimmed.isEmpty() || !handler) {
        return false;
    }
    {
        QMutexLocker locker(&m_mutex);
        m_functions.insert(trimmed, std::move(handler));
    }
    notifyChanged();
    return true;
}

bool FyreElementRegistry::unregisterFunction(const QString& name) {
    bool removed = false;
    {
        QMutexLocker locker(&m_mutex);
        removed = m_functions.remove(name.trimmed()) > 0;
    }
    if (removed) {
        notifyChanged();
    }
    return removed;
}

bool FyreElementRegistry::hasFunction(QStringView name) const {
    QMutexLocker locker(&m_mutex);
    return m_functions.contains(name.trimmed().toString());
}

QStringList FyreElementRegistry::registeredFunctionNames() const {
    QMutexLocker locker(&m_mutex);
    QStringList names = m_functions.keys();
    names.sort(Qt::CaseSensitive);
    return names;
}

QString FyreElementRegistry::invokeFunction(
    TabId tabId,
    NodeId nodeId,
    const QString& name,
    const QString& argumentJson) const {
    NativeFunctionHandler fn;
    {
        QMutexLocker locker(&m_mutex);
        fn = m_functions.value(name.trimmed());
    }
    if (!fn) {
        const QJsonObject err{
            {QStringLiteral("ok"), false},
            {QStringLiteral("error"), QStringLiteral("UNKNOWN_FUNCTION")},
            {QStringLiteral("message"), QStringLiteral("Native function '%1' is not registered.").arg(name)},
        };
        return QString::fromUtf8(QJsonDocument(err).toJson(QJsonDocument::Compact));
    }
    return fn(tabId, nodeId, argumentJson);
}

void FyreElementRegistry::registerModifier(
    const QString& name,
    FyreQtStyleParser::CustomModifierHandler handler,
    ModifierContext context) {
    FyreQtStyleParser::registerCustomModifier(name, std::move(handler), context);
    notifyChanged();
}

bool FyreElementRegistry::unregisterModifier(const QString& name) {
    const bool removed = FyreQtStyleParser::unregisterCustomModifier(name);
    if (removed) {
        notifyChanged();
    }
    return removed;
}

bool FyreElementRegistry::isKnownTag(QStringView tag) const {
    QMutexLocker locker(&m_mutex);
    return m_elementsByExactTag.contains(tag.toString());
}

std::optional<ElementDescriptor> FyreElementRegistry::lookup(QStringView tag) const {
    QMutexLocker locker(&m_mutex);
    const auto it = m_elementsByExactTag.constFind(tag.toString());
    if (it != m_elementsByExactTag.cend()) {
        return it.value();
    }
    return std::nullopt;
}

QString FyreElementRegistry::resolveCanonicalTag(
    QStringView tag,
    bool* wasCasingTypo,
    bool* wasUnknown) const {
    if (wasCasingTypo != nullptr) {
        *wasCasingTypo = false;
    }
    if (wasUnknown != nullptr) {
        *wasUnknown = false;
    }

    const QString raw = tag.toString();
    QMutexLocker locker(&m_mutex);
    if (m_elementsByExactTag.contains(raw)) {
        return raw;
    }
    const auto it = m_lowerToCanonicalTag.constFind(raw.toLower());
    if (it == m_lowerToCanonicalTag.cend()) {
        if (wasUnknown != nullptr) {
            *wasUnknown = true;
        }
        return raw;
    }
    if (wasCasingTypo != nullptr) {
        *wasCasingTypo = true;
    }
    return it.value();
}

QStringList FyreElementRegistry::registeredTagNames(bool includeEnvelopeTags) const {
    QMutexLocker locker(&m_mutex);
    QStringList out;
    out.reserve(m_elementsByExactTag.size());
    for (auto it = m_elementsByExactTag.cbegin(); it != m_elementsByExactTag.cend(); ++it) {
        if (!includeEnvelopeTags && it->isEnvelopeTag) {
            continue;
        }
        out.append(it.key());
    }
    out.sort(Qt::CaseSensitive);
    return out;
}

DialectManifest FyreElementRegistry::makeDialectManifest(const QStringList& capabilityIds) const {
    DialectManifest manifest;
    manifest.dialect = QString(fyre::bridge::kDialectName);
    manifest.contentType = QString(fyre::bridge::kVmlMediaType);
    manifest.vssMediaType = QString(fyre::bridge::kVssMediaType);

    {
        QMutexLocker locker(&m_mutex);
        QStringList tags = m_elementsByExactTag.keys();
        tags.sort(Qt::CaseSensitive);
        for (const QString& tag : tags) {
            const ElementDescriptor& desc = m_elementsByExactTag.value(tag);
            if (desc.isEnvelopeTag) {
                continue;
            }
            manifest.elements.append(desc.spec);
        }
        manifest.nativeFunctions = m_functions.keys();
        manifest.nativeFunctions.sort(Qt::CaseSensitive);
    }

    manifest.modifiers = FyreQtStyleParser::registeredModifierNames();
    manifest.capabilityIds = capabilityIds;
    manifest.capabilityIds.sort(Qt::CaseSensitive);
    return manifest;
}

DialectCapabilities FyreElementRegistry::makeDialectCapabilities() const {
    DialectCapabilities caps = DialectCapabilities::qtDefault();
    for (const QString& tag : registeredTagNames(false)) {
        caps.registerElement(tag);
    }
    for (const QString& mod : FyreQtStyleParser::registeredModifierNames()) {
        caps.registerModifier(mod);
    }
    caps.setSignatureProbe([](QStringView stmt) {
        return FyreQtStyleParser::probeModifierSignature(stmt);
    });
    return caps;
}

quint64 FyreElementRegistry::addChangeListener(ChangeListener listener) {
    QMutexLocker locker(&m_mutex);
    const quint64 token = m_nextListenerToken++;
    m_changeListeners.insert(token, std::move(listener));
    return token;
}

void FyreElementRegistry::removeChangeListener(quint64 token) {
    QMutexLocker locker(&m_mutex);
    m_changeListeners.remove(token);
}

void FyreElementRegistry::notifyChanged() {
    QVector<ChangeListener> copy;
    {
        QMutexLocker locker(&m_mutex);
        copy = m_changeListeners.values().toVector();
    }
    for (const auto& fn : copy) {
        if (fn) {
            fn();
        }
    }
}

} // namespace fyre::qt
