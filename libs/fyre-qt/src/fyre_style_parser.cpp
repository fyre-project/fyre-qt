#include "fyre/qt/fyre_style_parser.h"

#include "fyre/qt/fyre_diagnostics.h"

#include <QColor>
#include <QFont>
#include <QHash>
#include <QMutex>
#include <QMutexLocker>
#include <QRegularExpression>
#include <QSet>

#include <algorithm>
#include <cmath>
#include <list>
#include <string>
#include <unordered_map>

namespace fyre::qt {

namespace {

using fyre::bridge::NodeId;

struct CustomModifierEntry {
    QString rawName;
    ModifierContext context = ModifierContext::View;
    FyreQtStyleParser::CustomModifierHandler handler;
};

struct CachedStyleValue {
    FyreQtStyle style;
    QVector<Diagnostic> diagnostics;
};

struct StyleParserState {
    QMutex mutex;
    QHash<QString, CustomModifierEntry> customModifiers;
    quint64 generation = 1;
    quint64 cacheHits = 0;
    quint64 cacheMisses = 0;

    using LruList = std::list<std::pair<std::string, CachedStyleValue>>;
    LruList lruOrder;
    std::unordered_map<std::string, LruList::iterator> lruIndex;
};

StyleParserState& parserState() {
    static StyleParserState state;
    return state;
}

bool isIdentStart(QChar ch) {
    return ch.isLetter() || ch == u'_';
}

bool isIdentChar(QChar ch) {
    return ch.isLetterOrNumber() || ch == u'_' || ch == u'-';
}

bool isUnquotedDollarToken(QStringView raw) {
    const QStringView s = raw.trimmed();
    return s.size() >= 2 && s.front() == u'$' && isIdentStart(s[1]);
}

bool containsUnquotedDollarReference(QStringView argText) {
    QChar quote;
    bool escaped = false;
    const qsizetype len = argText.size();
    for (qsizetype i = 0; i < len; ++i) {
        const QChar ch = argText[i];
        if (escaped) {
            escaped = false;
            continue;
        }
        if (!quote.isNull()) {
            if (ch == u'\\') {
                escaped = true;
            } else if (ch == quote) {
                quote = QChar();
            }
            continue;
        }
        if (ch == u'"' || ch == u'\'') {
            quote = ch;
            continue;
        }
        if (ch == u'$' && i + 1 < len && isIdentStart(argText[i + 1])) {
            return true;
        }
    }
    return false;
}

QString normalizeModifierName(QStringView rawName) {
    QString out;
    out.reserve(rawName.size());
    for (QChar ch : rawName) {
        if (ch != u'-' && ch != u'_') {
            out.append(ch.toLower());
        }
    }
    return out;
}

QString unquote(QStringView raw) {
    const QStringView trimmed = raw.trimmed();
    if (trimmed.size() >= 2
        && ((trimmed.front() == u'"' && trimmed.back() == u'"')
            || (trimmed.front() == u'\'' && trimmed.back() == u'\''))) {
        QString out;
        out.reserve(trimmed.size() - 2);
        const QChar quote = trimmed.front();
        bool escaped = false;
        for (qsizetype i = 1; i < trimmed.size() - 1; ++i) {
            const QChar ch = trimmed[i];
            if (escaped) {
                out.append(ch);
                escaped = false;
            } else if (ch == u'\\') {
                escaped = true;
            } else if (ch == quote) {
                break;
            } else {
                out.append(ch);
            }
        }
        return out;
    }
    return trimmed.toString();
}

QString stripLeadingDotEnum(QStringView raw) {
    QString s = unquote(raw).trimmed();
    if (s.startsWith(u'.') && s.size() > 1 && s[1].isLetter()) {
        s.remove(0, 1);
    }
    return s;
}

QStringList splitTopLevel(QStringView input, QChar delimiter) {
    QStringList parts;
    QString current;
    int parenDepth = 0;
    QChar quote;
    bool escaped = false;

    for (QChar ch : input) {
        if (escaped) {
            current.append(ch);
            escaped = false;
            continue;
        }
        if (!quote.isNull()) {
            current.append(ch);
            if (ch == u'\\') {
                escaped = true;
            } else if (ch == quote) {
                quote = QChar();
            }
            continue;
        }
        if (ch == u'"' || ch == u'\'') {
            quote = ch;
            current.append(ch);
        } else if (ch == u'(') {
            ++parenDepth;
            current.append(ch);
        } else if (ch == u')') {
            if (parenDepth > 0) {
                --parenDepth;
            }
            current.append(ch);
        } else if (ch == delimiter && parenDepth == 0) {
            parts.append(current.trimmed());
            current.clear();
        } else {
            current.append(ch);
        }
    }

    if (!current.trimmed().isEmpty() || !parts.isEmpty()) {
        const QString tail = current.trimmed();
        if (!tail.isEmpty()) {
            parts.append(tail);
        }
    }
    return parts;
}

void addWarning(
    QVector<Diagnostic>* diagnostics,
    std::optional<NodeId> nodeId,
    QAnyStringView code,
    const QString& message) {
    if (diagnostics != nullptr) {
        diagnostics->append(Diagnostic{DiagnosticSeverity::Warning, code.toString(), message, nodeId});
    }
}

std::optional<double> parseNumber(QStringView raw, bool* wasNonFinite = nullptr) {
    if (wasNonFinite != nullptr) {
        *wasNonFinite = false;
    }
    QString s = unquote(raw).trimmed();
    if (s.compare(QLatin1StringView("nan"), Qt::CaseInsensitive) == 0
        || s.compare(QLatin1StringView("inf"), Qt::CaseInsensitive) == 0
        || s.compare(QLatin1StringView("-inf"), Qt::CaseInsensitive) == 0
        || s.compare(QLatin1StringView("+inf"), Qt::CaseInsensitive) == 0
        || s.compare(QLatin1StringView("infinity"), Qt::CaseInsensitive) == 0
        || s.compare(QLatin1StringView("-infinity"), Qt::CaseInsensitive) == 0) {
        if (wasNonFinite != nullptr) {
            *wasNonFinite = true;
        }
        return std::nullopt;
    }
    if (s.startsWith(QLatin1StringView(".degrees("), Qt::CaseInsensitive) && s.endsWith(u')')) {
        s = s.mid(9, s.size() - 10).trimmed();
    } else if (s.startsWith(QLatin1StringView("degrees("), Qt::CaseInsensitive) && s.endsWith(u')')) {
        s = s.mid(8, s.size() - 9).trimmed();
    }
    if (s.endsWith(QLatin1StringView("px"), Qt::CaseInsensitive)) {
        s.chop(2);
        s = s.trimmed();
    } else if (s.endsWith(QLatin1StringView("dp"), Qt::CaseInsensitive)) {
        s.chop(2);
        s = s.trimmed();
    } else if (s.endsWith(QLatin1StringView("deg"), Qt::CaseInsensitive)) {
        s.chop(3);
        s = s.trimmed();
    }
    bool ok = false;
    const double val = s.toDouble(&ok);
    if (!ok) {
        return std::nullopt;
    }
    if (!std::isfinite(val)) {
        if (wasNonFinite != nullptr) {
            *wasNonFinite = true;
        }
        return std::nullopt;
    }
    return val;
}

std::optional<bool> parseBool(QStringView raw) {
    const QString s = stripLeadingDotEnum(raw).toLower();
    if (s == QLatin1StringView("true") || s == QLatin1StringView("1") || s == QLatin1StringView("yes")) {
        return true;
    }
    if (s == QLatin1StringView("false") || s == QLatin1StringView("0") || s == QLatin1StringView("no")) {
        return false;
    }
    return std::nullopt;
}

std::optional<QString> parseColor(QStringView raw) {
    const QString s = stripLeadingDotEnum(raw).trimmed();
    if (s.isEmpty()) {
        return std::nullopt;
    }
    const QString lowered = s.toLower();
    if (lowered == QLatin1StringView("transparent") || lowered == QLatin1StringView("clear")) {
        return QStringLiteral("transparent");
    }
    if (lowered == QLatin1StringView("primary")) {
        return QStringLiteral("theme:primary");
    }
    if (lowered == QLatin1StringView("secondary")) {
        return QStringLiteral("theme:secondary");
    }
    if (lowered == QLatin1StringView("accent")) {
        return QStringLiteral("theme:accent");
    }
    if (lowered == QLatin1StringView("blue")) {
        return QStringLiteral("#7aa2f7");
    }
    if (lowered == QLatin1StringView("green") || lowered == QLatin1StringView("mint")) {
        return QStringLiteral("#9ece6a");
    }
    if (lowered == QLatin1StringView("orange") || lowered == QLatin1StringView("yellow")) {
        return QStringLiteral("#e0af68");
    }
    if (lowered == QLatin1StringView("red") || lowered == QLatin1StringView("pink")) {
        return QStringLiteral("#f7768e");
    }
    if (lowered == QLatin1StringView("purple") || lowered == QLatin1StringView("indigo")) {
        return QStringLiteral("#bb9af7");
    }
    if (lowered == QLatin1StringView("cyan") || lowered == QLatin1StringView("teal")) {
        return QStringLiteral("#7dcfff");
    }

    static const QRegularExpression kRgbaRe(
        QStringLiteral("^rgba?\\(\\s*(\\d{1,3})\\s*,\\s*(\\d{1,3})\\s*,\\s*(\\d{1,3})(?:\\s*,\\s*([0-9.]+))?\\s*\\)$"),
        QRegularExpression::CaseInsensitiveOption);
    if (const auto m = kRgbaRe.match(s); m.hasMatch()) {
        const int r = std::clamp(m.captured(1).toInt(), 0, 255);
        const int g = std::clamp(m.captured(2).toInt(), 0, 255);
        const int b = std::clamp(m.captured(3).toInt(), 0, 255);
        double a = 1.0;
        if (!m.captured(4).isEmpty()) {
            bool ok = false;
            const double parsedA = m.captured(4).toDouble(&ok);
            if (!ok || !std::isfinite(parsedA)) {
                return std::nullopt;
            }
            a = parsedA > 1.0 ? std::clamp(parsedA / 255.0, 0.0, 1.0) : std::clamp(parsedA, 0.0, 1.0);
        }
        const QColor color(r, g, b, static_cast<int>(std::lround(a * 255.0)));
        return color.name(QColor::HexArgb);
    }

    const QColor c = QColor::fromString(s);
    if (!c.isValid()) {
        return std::nullopt;
    }
    if (c.alpha() < 255) {
        return c.name(QColor::HexArgb);
    }
    return c.name(QColor::HexRgb);
}

std::optional<int> parseFontWeight(QStringView raw) {
    const QString s = stripLeadingDotEnum(raw).toLower();
    if (s == QLatin1StringView("thin") || s == QLatin1StringView("ultralight")) {
        return static_cast<int>(QFont::Thin);
    }
    if (s == QLatin1StringView("extralight") || s == QLatin1StringView("extra-light")) {
        return static_cast<int>(QFont::ExtraLight);
    }
    if (s == QLatin1StringView("light")) {
        return static_cast<int>(QFont::Light);
    }
    if (s == QLatin1StringView("normal") || s == QLatin1StringView("regular")) {
        return static_cast<int>(QFont::Normal);
    }
    if (s == QLatin1StringView("medium")) {
        return static_cast<int>(QFont::Medium);
    }
    if (s == QLatin1StringView("semibold") || s == QLatin1StringView("semi-bold") || s == QLatin1StringView("demibold")) {
        return static_cast<int>(QFont::DemiBold);
    }
    if (s == QLatin1StringView("bold")) {
        return static_cast<int>(QFont::Bold);
    }
    if (s == QLatin1StringView("extrabold") || s == QLatin1StringView("extra-bold") || s == QLatin1StringView("heavy")) {
        return static_cast<int>(QFont::ExtraBold);
    }
    if (s == QLatin1StringView("black")) {
        return static_cast<int>(QFont::Black);
    }
    if (const auto num = parseNumber(s); num.has_value()) {
        const int w = static_cast<int>(std::lround(*num));
        if (w >= 100 && w <= 1000) {
            return w;
        }
    }
    return std::nullopt;
}

std::optional<double> parseNamedFontTokenSize(QStringView raw) {
    const QString s = stripLeadingDotEnum(raw).toLower();
    if (s == QLatin1StringView("largetitle")) return 28.0;
    if (s == QLatin1StringView("title")) return 22.0;
    if (s == QLatin1StringView("title2")) return 19.0;
    if (s == QLatin1StringView("title3")) return 17.0;
    if (s == QLatin1StringView("headline")) return 15.0;
    if (s == QLatin1StringView("subheadline")) return 13.0;
    if (s == QLatin1StringView("body")) return 14.0;
    if (s == QLatin1StringView("callout")) return 14.0;
    if (s == QLatin1StringView("footnote")) return 12.0;
    if (s == QLatin1StringView("caption") || s == QLatin1StringView("caption2")) return 11.0;
    return std::nullopt;
}

bool isValidAttrName(QStringView raw) {
    if (raw.isEmpty() || !isIdentStart(raw.front())) {
        return false;
    }
    for (QChar ch : raw) {
        if (!isIdentChar(ch)) {
            return false;
        }
    }
    return true;
}

ParsedModifierCall parseModifierCall(const QString& modName, QStringView argText) {
    ParsedModifierCall out;
    out.rawName = modName;
    out.normalizedName = normalizeModifierName(modName);
    out.rawArgs = argText.toString();

    const QStringList parts = splitTopLevel(argText, u',');
    for (const QString& part : parts) {
        if (part.isEmpty()) {
            continue;
        }
        int parenDepth = 0;
        QChar quote;
        bool escaped = false;
        qsizetype sepPos = -1;
        for (qsizetype i = 0; i < part.size(); ++i) {
            const QChar ch = part[i];
            if (escaped) {
                escaped = false;
                continue;
            }
            if (!quote.isNull()) {
                if (ch == u'\\') {
                    escaped = true;
                } else if (ch == quote) {
                    quote = QChar();
                }
                continue;
            }
            if (ch == u'"' || ch == u'\'') {
                quote = ch;
            } else if (ch == u'(') {
                ++parenDepth;
            } else if (ch == u')') {
                if (parenDepth > 0) {
                    --parenDepth;
                }
            } else if ((ch == u'=' || ch == u':') && parenDepth == 0) {
                const QString candidateKey = part.left(i).trimmed();
                if (isValidAttrName(candidateKey)
                    && !(ch == u':' && i + 2 < part.size() && part[i + 1] == u'/' && part[i + 2] == u'/')) {
                    sepPos = i;
                    break;
                }
            }
        }

        if (sepPos > 0) {
            const QString key = part.left(sepPos).trimmed().toLower();
            const QString val = part.mid(sepPos + 1).trimmed();
            out.named.insert(key, val);
        } else {
            out.positional.append(part);
        }
    }
    return out;
}

bool applyEdgeInsets(
    const ParsedModifierCall& args,
    double& top,
    double& right,
    double& bottom,
    double& left,
    const QString& modName,
    std::optional<NodeId> nodeId,
    QVector<Diagnostic>* diagnostics) {
    bool appliedAny = false;

    if (!args.positional.isEmpty()) {
        if (args.positional.size() == 1) {
            bool nonFin = false;
            const auto v = parseNumber(args.positional[0], &nonFin);
            if (!v.has_value() || *v < 0.0) {
                addWarning(diagnostics, nodeId,
                    (nonFin || (v.has_value() && *v < 0.0)) ? DiagnosticCodes::kAttributeSanitized : DiagnosticCodes::kInvalidModifierArg,
                    QStringLiteral("Invalid numeric value '%1' in %2().").arg(args.positional[0], modName));
                return false;
            }
            top = right = bottom = left = *v;
            appliedAny = true;
        } else if (args.positional.size() == 2) {
            const auto v = parseNumber(args.positional[0]);
            const auto h = parseNumber(args.positional[1]);
            if (!v.has_value() || !h.has_value() || *v < 0.0 || *h < 0.0) {
                addWarning(diagnostics, nodeId, DiagnosticCodes::kInvalidModifierArg,
                    QStringLiteral("Invalid values in %1().").arg(modName));
                return false;
            }
            top = bottom = *v;
            left = right = *h;
            appliedAny = true;
        } else if (args.positional.size() == 4) {
            const auto t = parseNumber(args.positional[0]);
            const auto r = parseNumber(args.positional[1]);
            const auto b = parseNumber(args.positional[2]);
            const auto l = parseNumber(args.positional[3]);
            if (!t.has_value() || !r.has_value() || !b.has_value() || !l.has_value()
                || *t < 0.0 || *r < 0.0 || *b < 0.0 || *l < 0.0) {
                addWarning(diagnostics, nodeId, DiagnosticCodes::kInvalidModifierArg,
                    QStringLiteral("Invalid 4-side values in %1().").arg(modName));
                return false;
            }
            top = *t;
            right = *r;
            bottom = *b;
            left = *l;
            appliedAny = true;
        } else {
            addWarning(diagnostics, nodeId, DiagnosticCodes::kInvalidModifierArg,
                QStringLiteral("Unexpected positional argument count in %1().").arg(modName));
            return false;
        }
    }

    for (auto it = args.named.cbegin(); it != args.named.cend(); ++it) {
        bool nonFin = false;
        const auto val = parseNumber(it.value(), &nonFin);
        if (!val.has_value() || *val < 0.0) {
            addWarning(diagnostics, nodeId,
                (nonFin || (val.has_value() && *val < 0.0)) ? DiagnosticCodes::kAttributeSanitized : DiagnosticCodes::kInvalidModifierArg,
                QStringLiteral("Invalid value '%1' for '%2' in %3().").arg(it.value(), it.key(), modName));
            continue;
        }
        if (it.key() == QLatin1StringView("all")) {
            top = right = bottom = left = *val;
            appliedAny = true;
        } else if (it.key() == QLatin1StringView("horizontal") || it.key() == QLatin1StringView("h")) {
            left = right = *val;
            appliedAny = true;
        } else if (it.key() == QLatin1StringView("vertical") || it.key() == QLatin1StringView("v")) {
            top = bottom = *val;
            appliedAny = true;
        } else if (it.key() == QLatin1StringView("top")) {
            top = *val;
            appliedAny = true;
        } else if (it.key() == QLatin1StringView("right") || it.key() == QLatin1StringView("trailing")) {
            right = *val;
            appliedAny = true;
        } else if (it.key() == QLatin1StringView("bottom")) {
            bottom = *val;
            appliedAny = true;
        } else if (it.key() == QLatin1StringView("left") || it.key() == QLatin1StringView("leading")) {
            left = *val;
            appliedAny = true;
        } else {
            addWarning(diagnostics, nodeId, DiagnosticCodes::kInvalidModifierArg,
                QStringLiteral("Unknown named parameter '%1' in %2().").arg(it.key(), modName));
        }
    }

    if (!appliedAny) {
        addWarning(diagnostics, nodeId, DiagnosticCodes::kInvalidModifierArg,
            QStringLiteral("Missing arguments in %1().").arg(modName));
    }
    return appliedAny;
}

const QHash<QString, ModifierContext>& builtInModifierContexts() {
    static const QHash<QString, ModifierContext> kMap = {
        {QStringLiteral("color"), ModifierContext::View},
        {QStringLiteral("foreground"), ModifierContext::View},
        {QStringLiteral("foregroundstyle"), ModifierContext::View},
        {QStringLiteral("background"), ModifierContext::View},
        {QStringLiteral("border"), ModifierContext::View},
        {QStringLiteral("borderwidth"), ModifierContext::View},
        {QStringLiteral("bordercolor"), ModifierContext::View},
        {QStringLiteral("radius"), ModifierContext::View},
        {QStringLiteral("cornerradius"), ModifierContext::View},
        {QStringLiteral("padding"), ModifierContext::View},
        {QStringLiteral("margins"), ModifierContext::View},
        {QStringLiteral("margin"), ModifierContext::View},
        {QStringLiteral("opacity"), ModifierContext::View},
        {QStringLiteral("scale"), ModifierContext::View},
        {QStringLiteral("scaleeffect"), ModifierContext::View},
        {QStringLiteral("rotation"), ModifierContext::View},
        {QStringLiteral("rotationeffect"), ModifierContext::View},
        {QStringLiteral("offset"), ModifierContext::View},
        {QStringLiteral("zindex"), ModifierContext::View},
        {QStringLiteral("width"), ModifierContext::View},
        {QStringLiteral("height"), ModifierContext::View},
        {QStringLiteral("minwidth"), ModifierContext::View},
        {QStringLiteral("minheight"), ModifierContext::View},
        {QStringLiteral("maxwidth"), ModifierContext::View},
        {QStringLiteral("maxheight"), ModifierContext::View},
        {QStringLiteral("frame"), ModifierContext::View},
        {QStringLiteral("fillwidth"), ModifierContext::View},
        {QStringLiteral("fillheight"), ModifierContext::View},
        {QStringLiteral("clip"), ModifierContext::View},
        {QStringLiteral("clipped"), ModifierContext::View},
        {QStringLiteral("visible"), ModifierContext::View},
        {QStringLiteral("alignment"), ModifierContext::View},
        {QStringLiteral("spacing"), ModifierContext::View},
        {QStringLiteral("elevation"), ModifierContext::View},
        {QStringLiteral("shadow"), ModifierContext::View},
        // Text context-specific modifiers
        {QStringLiteral("font"), ModifierContext::View},
        {QStringLiteral("fontsize"), ModifierContext::View},
        {QStringLiteral("fontweight"), ModifierContext::View},
        {QStringLiteral("fontfamily"), ModifierContext::View},
        {QStringLiteral("fontitalic"), ModifierContext::Text},
        {QStringLiteral("fontmono"), ModifierContext::Text},
        {QStringLiteral("bold"), ModifierContext::Text},
        {QStringLiteral("italic"), ModifierContext::Text},
        {QStringLiteral("underline"), ModifierContext::Text},
        {QStringLiteral("strikethrough"), ModifierContext::Text},
        {QStringLiteral("linelimit"), ModifierContext::View},
        {QStringLiteral("kerning"), ModifierContext::Text},
        // Image context-specific modifiers
        {QStringLiteral("resizable"), ModifierContext::Image},
        {QStringLiteral("aspectratio"), ModifierContext::View},
        {QStringLiteral("contentmode"), ModifierContext::View},
        // Shape context-specific modifiers
        {QStringLiteral("fill"), ModifierContext::Shape},
        {QStringLiteral("stroke"), ModifierContext::Shape},
        {QStringLiteral("strokeborder"), ModifierContext::Shape},
        {QStringLiteral("trim"), ModifierContext::Shape},
        // Event & unidirectional presentation modifiers
        {QStringLiteral("ontapgesture"), ModifierContext::Event},
        {QStringLiteral("onlongpressgesture"), ModifierContext::Event},
        {QStringLiteral("onappear"), ModifierContext::Event},
        {QStringLiteral("ondisappear"), ModifierContext::Event},
        {QStringLiteral("onsubmit"), ModifierContext::Event},
        {QStringLiteral("onhover"), ModifierContext::Event},
        {QStringLiteral("refreshable"), ModifierContext::Event},
        {QStringLiteral("task"), ModifierContext::Event},
        {QStringLiteral("sheet"), ModifierContext::Event},
        {QStringLiteral("alert"), ModifierContext::Event},
        {QStringLiteral("popover"), ModifierContext::Event},
        {QStringLiteral("fullscreencover"), ModifierContext::Event},
    };
    return kMap;
}

bool preservesTextContext(QStringView norm) {
    return norm == QLatin1StringView("color")
        || norm == QLatin1StringView("foreground")
        || norm == QLatin1StringView("foregroundstyle")
        || norm == QLatin1StringView("font")
        || norm == QLatin1StringView("fontsize")
        || norm == QLatin1StringView("fontweight")
        || norm == QLatin1StringView("fontfamily")
        || norm == QLatin1StringView("linelimit");
}

bool isContextSpecificForElement(ModifierContext modCtx, ElementModifierCategory elemCat) {
    if (elemCat == ElementModifierCategory::Text && modCtx == ModifierContext::Text) {
        return true;
    }
    if (elemCat == ElementModifierCategory::Image && modCtx == ModifierContext::Image) {
        return true;
    }
    if (elemCat == ElementModifierCategory::Shape && modCtx == ModifierContext::Shape) {
        return true;
    }
    return false;
}

std::optional<CustomModifierEntry> lookupCustomModifier(const QString& norm) {
    auto& st = parserState();
    QMutexLocker locker(&st.mutex);
    const auto it = st.customModifiers.constFind(norm);
    if (it == st.customModifiers.cend()) {
        return std::nullopt;
    }
    return it.value();
}

bool applySingleModifier(
    const QString& modName,
    const QString& norm,
    const ParsedModifierCall& args,
    FyreQtStyle& style,
    std::optional<NodeId> nodeId,
    QVector<Diagnostic>* diagnostics) {
    // Reject forbidden $-prefixed two-way binding syntax anywhere in modifier arguments (SPEC §11.1 FYRE-MOD-004)
    if (containsUnquotedDollarReference(args.rawArgs)) {
        addWarning(diagnostics, nodeId, DiagnosticCodes::kModifierSyntaxOrBudget,
            QStringLiteral("Forbidden '$' two-way binding syntax in %1(); use one-way attr(...) and CustomEvent instead.")
                .arg(modName));
        return false;
    }

    auto firstArg = [&]() -> QString {
        if (!args.positional.isEmpty()) {
            return args.positional.first();
        }
        if (!args.named.isEmpty()) {
            return args.named.cbegin().value();
        }
        return args.rawArgs;
    };

    if (const auto custom = lookupCustomModifier(norm); custom.has_value() && custom->handler) {
        QString err;
        if (!custom->handler(args, style, err)) {
            addWarning(diagnostics, nodeId, DiagnosticCodes::kInvalidModifierArg,
                err.isEmpty() ? QStringLiteral("Invalid arguments for custom modifier '%1'.").arg(modName) : err);
            return false;
        }
        return true;
    }

    if (norm == QLatin1StringView("color") || norm == QLatin1StringView("foreground")
        || norm == QLatin1StringView("foregroundstyle")) {
        if (const auto c = parseColor(firstArg()); c.has_value()) {
            style.color = *c;
            return true;
        }
        addWarning(diagnostics, nodeId, DiagnosticCodes::kInvalidModifierArg,
            QStringLiteral("Invalid color value '%1' in %2().").arg(firstArg(), modName));
        return false;
    }
    if (norm == QLatin1StringView("background")) {
        if (const auto c = parseColor(firstArg()); c.has_value()) {
            style.background = *c;
            return true;
        }
        addWarning(diagnostics, nodeId, DiagnosticCodes::kInvalidModifierArg,
            QStringLiteral("Invalid background color '%1'.").arg(firstArg()));
        return false;
    }
    if (norm == QLatin1StringView("border")) {
        bool any = false;
        if (args.named.contains(QStringLiteral("width"))) {
            bool nonFin = false;
            if (const auto w = parseNumber(args.named.value(QStringLiteral("width")), &nonFin); w.has_value() && *w >= 0.0) {
                style.borderWidth = *w;
                any = true;
            } else {
                addWarning(diagnostics, nodeId, nonFin ? DiagnosticCodes::kAttributeSanitized : DiagnosticCodes::kInvalidModifierArg,
                    QStringLiteral("Invalid border width '%1'.").arg(args.named.value(QStringLiteral("width"))));
                return false;
            }
        }
        if (args.named.contains(QStringLiteral("color"))) {
            if (const auto c = parseColor(args.named.value(QStringLiteral("color"))); c.has_value()) {
                style.borderColor = *c;
                any = true;
            } else {
                addWarning(diagnostics, nodeId, DiagnosticCodes::kInvalidModifierArg,
                    QStringLiteral("Invalid border color '%1'.").arg(args.named.value(QStringLiteral("color"))));
                return false;
            }
        }
        for (const QString& pos : args.positional) {
            if (const auto w = parseNumber(pos); w.has_value() && *w >= 0.0) {
                style.borderWidth = *w;
                any = true;
            } else if (const auto c = parseColor(pos); c.has_value()) {
                style.borderColor = *c;
                any = true;
            } else {
                addWarning(diagnostics, nodeId, DiagnosticCodes::kInvalidModifierArg,
                    QStringLiteral("Invalid border argument '%1'.").arg(pos));
                return false;
            }
        }
        if (any && style.borderWidth < 0.0) {
            style.borderWidth = 1.0;
        }
        if (!any) {
            addWarning(diagnostics, nodeId, DiagnosticCodes::kInvalidModifierArg,
                QStringLiteral("Empty border() modifier."));
            return false;
        }
        return true;
    }
    if (norm == QLatin1StringView("borderwidth")) {
        bool nonFin = false;
        if (const auto w = parseNumber(firstArg(), &nonFin); w.has_value() && *w >= 0.0) {
            style.borderWidth = *w;
            return true;
        }
        addWarning(diagnostics, nodeId, nonFin ? DiagnosticCodes::kAttributeSanitized : DiagnosticCodes::kInvalidModifierArg,
            QStringLiteral("Invalid borderWidth '%1'.").arg(firstArg()));
        return false;
    }
    if (norm == QLatin1StringView("bordercolor")) {
        if (const auto c = parseColor(firstArg()); c.has_value()) {
            style.borderColor = *c;
            return true;
        }
        addWarning(diagnostics, nodeId, DiagnosticCodes::kInvalidModifierArg,
            QStringLiteral("Invalid borderColor '%1'.").arg(firstArg()));
        return false;
    }
    if (norm == QLatin1StringView("radius") || norm == QLatin1StringView("cornerradius")) {
        bool nonFin = false;
        if (const auto r = parseNumber(firstArg(), &nonFin); r.has_value() && *r >= 0.0) {
            style.radius = *r;
            return true;
        }
        addWarning(diagnostics, nodeId, nonFin ? DiagnosticCodes::kAttributeSanitized : DiagnosticCodes::kInvalidModifierArg,
            QStringLiteral("Invalid radius '%1'.").arg(firstArg()));
        return false;
    }
    if (norm == QLatin1StringView("padding")) {
        return applyEdgeInsets(args, style.padTop, style.padRight, style.padBottom, style.padLeft,
            modName, nodeId, diagnostics);
    }
    if (norm == QLatin1StringView("margins") || norm == QLatin1StringView("margin")) {
        return applyEdgeInsets(args, style.marginTop, style.marginRight, style.marginBottom, style.marginLeft,
            modName, nodeId, diagnostics);
    }
    if (norm == QLatin1StringView("opacity")) {
        bool nonFin = false;
        const auto o = parseNumber(firstArg(), &nonFin);
        if (o.has_value() && *o >= 0.0 && *o <= 1.0) {
            style.opacity = *o;
            return true;
        }
        addWarning(diagnostics, nodeId,
            (nonFin || o.has_value()) ? DiagnosticCodes::kAttributeSanitized : DiagnosticCodes::kInvalidModifierArg,
            QStringLiteral("Invalid opacity '%1' (expected 0.0..1.0).").arg(firstArg()));
        return false;
    }
    if (norm == QLatin1StringView("scale") || norm == QLatin1StringView("scaleeffect")) {
        bool nonFin = false;
        if (const auto s = parseNumber(firstArg(), &nonFin); s.has_value() && *s >= 0.0) {
            style.scale = *s;
            return true;
        }
        addWarning(diagnostics, nodeId, nonFin ? DiagnosticCodes::kAttributeSanitized : DiagnosticCodes::kInvalidModifierArg,
            QStringLiteral("Invalid scale '%1'.").arg(firstArg()));
        return false;
    }
    if (norm == QLatin1StringView("rotation") || norm == QLatin1StringView("rotationeffect")) {
        bool nonFin = false;
        if (const auto r = parseNumber(firstArg(), &nonFin); r.has_value()) {
            style.rotation = *r;
            style.hasRotation = true;
            return true;
        }
        addWarning(diagnostics, nodeId, nonFin ? DiagnosticCodes::kAttributeSanitized : DiagnosticCodes::kInvalidModifierArg,
            QStringLiteral("Invalid rotation '%1'.").arg(firstArg()));
        return false;
    }
    if (norm == QLatin1StringView("offset")) {
        bool any = false;
        if (args.named.contains(QStringLiteral("x"))) {
            if (const auto v = parseNumber(args.named.value(QStringLiteral("x"))); v.has_value()) {
                style.offsetX = *v;
                any = true;
            } else {
                addWarning(diagnostics, nodeId, DiagnosticCodes::kAttributeSanitized, QStringLiteral("Invalid offset x."));
                return false;
            }
        }
        if (args.named.contains(QStringLiteral("y"))) {
            if (const auto v = parseNumber(args.named.value(QStringLiteral("y"))); v.has_value()) {
                style.offsetY = *v;
                any = true;
            } else {
                addWarning(diagnostics, nodeId, DiagnosticCodes::kAttributeSanitized, QStringLiteral("Invalid offset y."));
                return false;
            }
        }
        if (!any && args.positional.size() >= 1) {
            if (const auto vx = parseNumber(args.positional[0]); vx.has_value()) {
                style.offsetX = *vx;
                any = true;
            }
            if (args.positional.size() >= 2) {
                if (const auto vy = parseNumber(args.positional[1]); vy.has_value()) {
                    style.offsetY = *vy;
                    any = true;
                }
            }
        }
        if (any) {
            style.hasOffset = true;
            return true;
        }
        addWarning(diagnostics, nodeId, DiagnosticCodes::kInvalidModifierArg, QStringLiteral("Invalid offset() arguments."));
        return false;
    }
    if (norm == QLatin1StringView("zindex")) {
        bool nonFin = false;
        if (const auto z = parseNumber(firstArg(), &nonFin); z.has_value()) {
            style.zIndex = *z;
            style.hasZIndex = true;
            return true;
        }
        addWarning(diagnostics, nodeId, nonFin ? DiagnosticCodes::kAttributeSanitized : DiagnosticCodes::kInvalidModifierArg,
            QStringLiteral("Invalid zIndex '%1'.").arg(firstArg()));
        return false;
    }
    if (norm == QLatin1StringView("width")) {
        bool nonFin = false;
        if (const auto w = parseNumber(firstArg(), &nonFin); w.has_value() && *w >= 0.0) {
            style.width = *w;
            return true;
        }
        addWarning(diagnostics, nodeId, nonFin ? DiagnosticCodes::kAttributeSanitized : DiagnosticCodes::kInvalidModifierArg,
            QStringLiteral("Invalid width '%1'.").arg(firstArg()));
        return false;
    }
    if (norm == QLatin1StringView("height")) {
        bool nonFin = false;
        if (const auto h = parseNumber(firstArg(), &nonFin); h.has_value() && *h >= 0.0) {
            style.height = *h;
            return true;
        }
        addWarning(diagnostics, nodeId, nonFin ? DiagnosticCodes::kAttributeSanitized : DiagnosticCodes::kInvalidModifierArg,
            QStringLiteral("Invalid height '%1'.").arg(firstArg()));
        return false;
    }
    if (norm == QLatin1StringView("minwidth")) {
        if (const auto w = parseNumber(firstArg()); w.has_value() && *w >= 0.0) {
            style.minWidth = *w;
            return true;
        }
        addWarning(diagnostics, nodeId, DiagnosticCodes::kInvalidModifierArg,
            QStringLiteral("Invalid minWidth '%1'.").arg(firstArg()));
        return false;
    }
    if (norm == QLatin1StringView("minheight")) {
        if (const auto h = parseNumber(firstArg()); h.has_value() && *h >= 0.0) {
            style.minHeight = *h;
            return true;
        }
        addWarning(diagnostics, nodeId, DiagnosticCodes::kInvalidModifierArg,
            QStringLiteral("Invalid minHeight '%1'.").arg(firstArg()));
        return false;
    }
    if (norm == QLatin1StringView("maxwidth")) {
        if (const auto w = parseNumber(firstArg()); w.has_value() && *w >= 0.0) {
            style.maxWidth = *w;
            return true;
        }
        addWarning(diagnostics, nodeId, DiagnosticCodes::kInvalidModifierArg,
            QStringLiteral("Invalid maxWidth '%1'.").arg(firstArg()));
        return false;
    }
    if (norm == QLatin1StringView("maxheight")) {
        if (const auto h = parseNumber(firstArg()); h.has_value() && *h >= 0.0) {
            style.maxHeight = *h;
            return true;
        }
        addWarning(diagnostics, nodeId, DiagnosticCodes::kInvalidModifierArg,
            QStringLiteral("Invalid maxHeight '%1'.").arg(firstArg()));
        return false;
    }
    if (norm == QLatin1StringView("frame")) {
        bool any = false;
        for (auto it = args.named.cbegin(); it != args.named.cend(); ++it) {
            const QString k = it.key();
            if (k == QLatin1StringView("alignment")) {
                style.alignment = stripLeadingDotEnum(it.value()).toLower();
                any = true;
                continue;
            }
            if (it.value().trimmed().compare(QLatin1StringView(".infinity"), Qt::CaseInsensitive) == 0
                || it.value().trimmed().compare(QLatin1StringView("infinity"), Qt::CaseInsensitive) == 0) {
                if (k == QLatin1StringView("maxwidth")) {
                    style.fillWidth = true;
                    any = true;
                } else if (k == QLatin1StringView("maxheight")) {
                    style.fillHeight = true;
                    any = true;
                }
                continue;
            }
            bool nonFin = false;
            const auto n = parseNumber(it.value(), &nonFin);
            if (!n.has_value() || *n < 0.0) {
                addWarning(diagnostics, nodeId, nonFin ? DiagnosticCodes::kAttributeSanitized : DiagnosticCodes::kInvalidModifierArg,
                    QStringLiteral("Invalid frame(%1: %2).").arg(k, it.value()));
                return false;
            }
            if (k == QLatin1StringView("width")) { style.width = *n; any = true; }
            else if (k == QLatin1StringView("height")) { style.height = *n; any = true; }
            else if (k == QLatin1StringView("minwidth")) { style.minWidth = *n; any = true; }
            else if (k == QLatin1StringView("minheight")) { style.minHeight = *n; any = true; }
            else if (k == QLatin1StringView("maxwidth")) { style.maxWidth = *n; any = true; }
            else if (k == QLatin1StringView("maxheight")) { style.maxHeight = *n; any = true; }
            else {
                addWarning(diagnostics, nodeId, DiagnosticCodes::kInvalidModifierArg,
                    QStringLiteral("Unknown frame() parameter '%1'.").arg(k));
                return false;
            }
        }
        if (!any) {
            addWarning(diagnostics, nodeId, DiagnosticCodes::kInvalidModifierArg, QStringLiteral("Empty frame() modifier."));
            return false;
        }
        return true;
    }
    if (norm == QLatin1StringView("fillwidth")) {
        if (args.rawArgs.isEmpty()) {
            style.fillWidth = true;
            return true;
        }
        if (const auto b = parseBool(firstArg()); b.has_value()) {
            style.fillWidth = *b;
            return true;
        }
        addWarning(diagnostics, nodeId, DiagnosticCodes::kInvalidModifierArg,
            QStringLiteral("Invalid boolean '%1' in fillWidth().").arg(firstArg()));
        return false;
    }
    if (norm == QLatin1StringView("fillheight")) {
        if (args.rawArgs.isEmpty()) {
            style.fillHeight = true;
            return true;
        }
        if (const auto b = parseBool(firstArg()); b.has_value()) {
            style.fillHeight = *b;
            return true;
        }
        addWarning(diagnostics, nodeId, DiagnosticCodes::kInvalidModifierArg,
            QStringLiteral("Invalid boolean '%1' in fillHeight().").arg(firstArg()));
        return false;
    }
    if (norm == QLatin1StringView("font")) {
        if (const auto sz = parseNamedFontTokenSize(firstArg()); sz.has_value()) {
            style.fontSize = *sz;
            const QString lowered = stripLeadingDotEnum(firstArg()).toLower();
            if (lowered.startsWith(QLatin1StringView("title"))
                || lowered == QLatin1StringView("headline")
                || lowered == QLatin1StringView("largetitle")) {
                style.fontWeight = static_cast<int>(QFont::DemiBold);
            }
            return true;
        }
        if (const auto sz = parseNumber(firstArg()); sz.has_value() && *sz > 0.0) {
            style.fontSize = *sz;
            return true;
        }
        addWarning(diagnostics, nodeId, DiagnosticCodes::kInvalidModifierArg,
            QStringLiteral("Invalid font() token '%1'.").arg(firstArg()));
        return false;
    }
    if (norm == QLatin1StringView("fontsize")) {
        if (const auto sz = parseNumber(firstArg()); sz.has_value() && *sz > 0.0) {
            style.fontSize = *sz;
            return true;
        }
        addWarning(diagnostics, nodeId, DiagnosticCodes::kInvalidModifierArg,
            QStringLiteral("Invalid fontSize '%1'.").arg(firstArg()));
        return false;
    }
    if (norm == QLatin1StringView("fontweight")) {
        if (const auto w = parseFontWeight(firstArg()); w.has_value()) {
            style.fontWeight = *w;
            return true;
        }
        addWarning(diagnostics, nodeId, DiagnosticCodes::kInvalidModifierArg,
            QStringLiteral("Invalid fontWeight '%1'.").arg(firstArg()));
        return false;
    }
    if (norm == QLatin1StringView("fontfamily")) {
        const QString fam = unquote(firstArg()).trimmed();
        if (!fam.isEmpty()) {
            style.fontFamily = fam;
            return true;
        }
        addWarning(diagnostics, nodeId, DiagnosticCodes::kInvalidModifierArg, QStringLiteral("Empty fontFamily()."));
        return false;
    }
    if (norm == QLatin1StringView("fontitalic") || norm == QLatin1StringView("italic")) {
        if (args.rawArgs.isEmpty()) {
            style.fontItalic = true;
            return true;
        }
        if (const auto b = parseBool(firstArg()); b.has_value()) {
            style.fontItalic = *b;
            return true;
        }
        addWarning(diagnostics, nodeId, DiagnosticCodes::kInvalidModifierArg,
            QStringLiteral("Invalid boolean '%1' in %2().").arg(firstArg(), modName));
        return false;
    }
    if (norm == QLatin1StringView("bold")) {
        const bool enable = args.rawArgs.isEmpty() ? true : parseBool(firstArg()).value_or(true);
        style.fontWeight = enable ? static_cast<int>(QFont::Bold) : static_cast<int>(QFont::Normal);
        return true;
    }
    if (norm == QLatin1StringView("underline")) {
        style.underline = args.rawArgs.isEmpty() ? true : parseBool(firstArg()).value_or(true);
        return true;
    }
    if (norm == QLatin1StringView("strikethrough")) {
        style.strikethrough = args.rawArgs.isEmpty() ? true : parseBool(firstArg()).value_or(true);
        return true;
    }
    if (norm == QLatin1StringView("linelimit")) {
        if (const auto n = parseNumber(firstArg()); n.has_value() && *n >= 1.0) {
            style.lineLimit = static_cast<int>(std::lround(*n));
            return true;
        }
        addWarning(diagnostics, nodeId, DiagnosticCodes::kInvalidModifierArg,
            QStringLiteral("Invalid lineLimit '%1'.").arg(firstArg()));
        return false;
    }
    if (norm == QLatin1StringView("kerning")) {
        if (const auto k = parseNumber(firstArg()); k.has_value()) {
            style.kerning = *k;
            style.hasKerning = true;
            return true;
        }
        addWarning(diagnostics, nodeId, DiagnosticCodes::kInvalidModifierArg,
            QStringLiteral("Invalid kerning '%1'.").arg(firstArg()));
        return false;
    }
    if (norm == QLatin1StringView("fontmono")) {
        if (args.rawArgs.isEmpty()) {
            style.fontMono = true;
            return true;
        }
        if (const auto b = parseBool(firstArg()); b.has_value()) {
            style.fontMono = *b;
            return true;
        }
        addWarning(diagnostics, nodeId, DiagnosticCodes::kInvalidModifierArg,
            QStringLiteral("Invalid boolean '%1' in fontMono().").arg(firstArg()));
        return false;
    }
    if (norm == QLatin1StringView("resizable")) {
        style.resizable = args.rawArgs.isEmpty() ? true : parseBool(firstArg()).value_or(true);
        return true;
    }
    if (norm == QLatin1StringView("aspectratio") || norm == QLatin1StringView("contentmode")) {
        const QString mode = stripLeadingDotEnum(
            args.named.value(QStringLiteral("contentmode"), firstArg())).toLower();
        if (mode == QLatin1StringView("fit") || mode == QLatin1StringView("fill")) {
            style.contentMode = mode;
            return true;
        }
        addWarning(diagnostics, nodeId, DiagnosticCodes::kInvalidModifierArg,
            QStringLiteral("Invalid contentMode '%1'.").arg(mode));
        return false;
    }
    if (norm == QLatin1StringView("fill")) {
        if (const auto c = parseColor(firstArg()); c.has_value()) {
            style.fillColor = *c;
            return true;
        }
        addWarning(diagnostics, nodeId, DiagnosticCodes::kInvalidModifierArg,
            QStringLiteral("Invalid fill color '%1'.").arg(firstArg()));
        return false;
    }
    if (norm == QLatin1StringView("stroke") || norm == QLatin1StringView("strokeborder")) {
        const bool isBorder = (norm == QLatin1StringView("strokeborder"));
        bool any = false;
        QString col;
        double lw = -1.0;
        if (args.named.contains(QStringLiteral("linewidth"))) {
            if (const auto w = parseNumber(args.named.value(QStringLiteral("linewidth"))); w.has_value() && *w >= 0.0) {
                lw = *w;
                any = true;
            } else {
                addWarning(diagnostics, nodeId, DiagnosticCodes::kInvalidModifierArg, QStringLiteral("Invalid stroke lineWidth."));
                return false;
            }
        }
        if (args.named.contains(QStringLiteral("color"))) {
            if (const auto c = parseColor(args.named.value(QStringLiteral("color"))); c.has_value()) {
                col = *c;
                any = true;
            } else {
                addWarning(diagnostics, nodeId, DiagnosticCodes::kInvalidModifierArg, QStringLiteral("Invalid stroke color."));
                return false;
            }
        }
        for (const QString& pos : args.positional) {
            if (const auto w = parseNumber(pos); w.has_value() && *w >= 0.0) {
                lw = *w;
                any = true;
            } else if (const auto c = parseColor(pos); c.has_value()) {
                col = *c;
                any = true;
            } else {
                addWarning(diagnostics, nodeId, DiagnosticCodes::kInvalidModifierArg,
                    QStringLiteral("Invalid stroke argument '%1'.").arg(pos));
                return false;
            }
        }
        if (!any) {
            addWarning(diagnostics, nodeId, DiagnosticCodes::kInvalidModifierArg, QStringLiteral("Empty stroke() modifier."));
            return false;
        }
        if (lw < 0.0) {
            lw = 2.0;
        }
        if (isBorder) {
            if (!col.isEmpty()) style.strokeBorderColor = col;
            style.strokeBorderWidth = lw;
        } else {
            if (!col.isEmpty()) style.strokeColor = col;
            style.strokeWidth = lw;
        }
        return true;
    }
    if (norm == QLatin1StringView("trim")) {
        double from = 0.0;
        double to = 1.0;
        if (args.named.contains(QStringLiteral("from"))) {
            const auto v = parseNumber(args.named.value(QStringLiteral("from")));
            if (!v.has_value() || *v < 0.0 || *v > 1.0) {
                addWarning(diagnostics, nodeId, DiagnosticCodes::kAttributeSanitized, QStringLiteral("Invalid trim(from:) value."));
                return false;
            }
            from = *v;
        } else if (args.positional.size() >= 1) {
            const auto v = parseNumber(args.positional[0]);
            if (!v.has_value() || *v < 0.0 || *v > 1.0) {
                addWarning(diagnostics, nodeId, DiagnosticCodes::kAttributeSanitized, QStringLiteral("Invalid trim() from value."));
                return false;
            }
            from = *v;
        }
        if (args.named.contains(QStringLiteral("to"))) {
            const auto v = parseNumber(args.named.value(QStringLiteral("to")));
            if (!v.has_value() || *v < 0.0 || *v > 1.0) {
                addWarning(diagnostics, nodeId, DiagnosticCodes::kAttributeSanitized, QStringLiteral("Invalid trim(to:) value."));
                return false;
            }
            to = *v;
        } else if (args.positional.size() >= 2) {
            const auto v = parseNumber(args.positional[1]);
            if (!v.has_value() || *v < 0.0 || *v > 1.0) {
                addWarning(diagnostics, nodeId, DiagnosticCodes::kAttributeSanitized, QStringLiteral("Invalid trim() to value."));
                return false;
            }
            to = *v;
        }
        style.trimFrom = from;
        style.trimTo = std::max(from, to);
        style.hasTrim = true;
        return true;
    }
    if (norm == QLatin1StringView("clip") || norm == QLatin1StringView("clipped")) {
        if (args.rawArgs.isEmpty()) {
            style.clip = true;
            return true;
        }
        if (const auto b = parseBool(firstArg()); b.has_value()) {
            style.clip = *b;
            return true;
        }
        addWarning(diagnostics, nodeId, DiagnosticCodes::kInvalidModifierArg,
            QStringLiteral("Invalid boolean '%1' in clip().").arg(firstArg()));
        return false;
    }
    if (norm == QLatin1StringView("visible")) {
        if (const auto b = parseBool(firstArg()); b.has_value()) {
            style.visible = *b;
            return true;
        }
        addWarning(diagnostics, nodeId, DiagnosticCodes::kInvalidModifierArg,
            QStringLiteral("Invalid boolean '%1' in visible().").arg(firstArg()));
        return false;
    }
    if (norm == QLatin1StringView("alignment")) {
        const QString align = stripLeadingDotEnum(firstArg()).toLower();
        if (align == QLatin1StringView("center") || align == QLatin1StringView("left")
            || align == QLatin1StringView("leading") || align == QLatin1StringView("right")
            || align == QLatin1StringView("trailing") || align == QLatin1StringView("top")
            || align == QLatin1StringView("bottom")) {
            if (align == QLatin1StringView("leading")) style.alignment = QStringLiteral("left");
            else if (align == QLatin1StringView("trailing")) style.alignment = QStringLiteral("right");
            else style.alignment = align;
            return true;
        }
        addWarning(diagnostics, nodeId, DiagnosticCodes::kInvalidModifierArg,
            QStringLiteral("Invalid alignment '%1'.").arg(align));
        return false;
    }
    if (norm == QLatin1StringView("spacing")) {
        if (const auto sp = parseNumber(firstArg()); sp.has_value() && *sp >= 0.0) {
            style.spacing = *sp;
            return true;
        }
        addWarning(diagnostics, nodeId, DiagnosticCodes::kInvalidModifierArg,
            QStringLiteral("Invalid spacing '%1'.").arg(firstArg()));
        return false;
    }
    if (norm == QLatin1StringView("elevation") || norm == QLatin1StringView("shadow")) {
        const QString val = args.named.value(QStringLiteral("radius"), firstArg());
        if (const auto el = parseNumber(val); el.has_value() && *el >= 0.0) {
            style.elevation = *el;
            return true;
        }
        addWarning(diagnostics, nodeId, DiagnosticCodes::kInvalidModifierArg,
            QStringLiteral("Invalid elevation/shadow '%1'.").arg(val));
        return false;
    }

    // Event-dispatching modifiers
    if (norm == QLatin1StringView("ontapgesture")) {
        const QString evName = unquote(args.named.value(QStringLiteral("perform"),
            args.named.value(QStringLiteral("action"), firstArg()))).trimmed();
        if (evName.isEmpty()) {
            addWarning(diagnostics, nodeId, DiagnosticCodes::kInvalidModifierArg, QStringLiteral("Missing event name in onTapGesture()."));
            return false;
        }
        int count = 1;
        if (args.named.contains(QStringLiteral("count"))) {
            if (const auto n = parseNumber(args.named.value(QStringLiteral("count"))); n.has_value() && *n >= 1.0) {
                count = static_cast<int>(std::lround(*n));
            }
        }
        style.eventHandlers.insert(QStringLiteral("onTapGesture"), evName);
        style.eventHandlers.insert(QStringLiteral("onTapGestureCount"), count);
        return true;
    }
    if (norm == QLatin1StringView("onlongpressgesture")
        || norm == QLatin1StringView("onappear")
        || norm == QLatin1StringView("ondisappear")
        || norm == QLatin1StringView("onsubmit")
        || norm == QLatin1StringView("onhover")
        || norm == QLatin1StringView("refreshable")
        || norm == QLatin1StringView("task")) {
        const QString evName = unquote(args.named.value(QStringLiteral("perform"),
            args.named.value(QStringLiteral("action"), firstArg()))).trimmed();
        if (evName.isEmpty()) {
            addWarning(diagnostics, nodeId, DiagnosticCodes::kInvalidModifierArg,
                QStringLiteral("Missing event name in %1().").arg(modName));
            return false;
        }
        QString key = modName;
        if (norm == QLatin1StringView("onlongpressgesture")) key = QStringLiteral("onLongPressGesture");
        else if (norm == QLatin1StringView("onappear")) key = QStringLiteral("onAppear");
        else if (norm == QLatin1StringView("ondisappear")) key = QStringLiteral("onDisappear");
        else if (norm == QLatin1StringView("onsubmit")) key = QStringLiteral("onSubmit");
        else if (norm == QLatin1StringView("onhover")) key = QStringLiteral("onHover");
        else if (norm == QLatin1StringView("refreshable")) key = QStringLiteral("refreshable");
        else if (norm == QLatin1StringView("task")) key = QStringLiteral("task");
        style.eventHandlers.insert(key, evName);
        return true;
    }

    // Unidirectional presentation modifiers (sheet, alert, popover, fullScreenCover):
    // Driven by one-way `attr(...)` / boolean / read-only attribute name; dismiss emits CustomEvent upward.
    if (norm == QLatin1StringView("sheet")
        || norm == QLatin1StringView("alert")
        || norm == QLatin1StringView("popover")
        || norm == QLatin1StringView("fullscreencover")) {
        const QString rawPresented = args.named.value(QStringLiteral("ispresented"),
            args.named.value(QStringLiteral("is_presented"),
                args.positional.size() >= 2 ? args.positional[1] : firstArg())).trimmed();
        if (rawPresented.isEmpty() || isUnquotedDollarToken(rawPresented)) {
            addWarning(diagnostics, nodeId, DiagnosticCodes::kModifierSyntaxOrBudget,
                QStringLiteral("Invalid isPresented argument '%1' in %2() (use one-way boolean or attr(...)).")
                    .arg(rawPresented, modName));
            return false;
        }

        QString key = norm;
        if (norm == QLatin1StringView("fullscreencover")) {
            key = QStringLiteral("fullScreenCover");
        }

        QVariantMap p;
        p.insert(QStringLiteral("kind"), key);
        if (const auto b = parseBool(rawPresented); b.has_value()) {
            p.insert(QStringLiteral("hasLiteralPresented"), true);
            p.insert(QStringLiteral("presented"), *b);
            p.insert(QStringLiteral("attributeName"), QString{});
        } else if (isValidAttrName(rawPresented)) {
            p.insert(QStringLiteral("hasLiteralPresented"), false);
            p.insert(QStringLiteral("presented"), false);
            p.insert(QStringLiteral("attributeName"), rawPresented);
        } else {
            addWarning(diagnostics, nodeId, DiagnosticCodes::kInvalidModifierArg,
                QStringLiteral("Expected boolean or one-way attribute in %1(isPresented:).").arg(modName));
            return false;
        }

        const QString dismissEvent = unquote(args.named.value(
            QStringLiteral("ondismiss"),
            args.named.value(QStringLiteral("dismiss"), QStringLiteral("dismiss")))).trimmed();
        p.insert(QStringLiteral("dismissEvent"), dismissEvent.isEmpty() ? QStringLiteral("dismiss") : dismissEvent);

        if (args.named.contains(QStringLiteral("title"))) {
            p.insert(QStringLiteral("title"), unquote(args.named.value(QStringLiteral("title"))));
        } else if (!args.positional.isEmpty() && args.positional.first() != rawPresented) {
            p.insert(QStringLiteral("title"), unquote(args.positional.first()));
        }
        if (args.named.contains(QStringLiteral("actions"))) {
            p.insert(QStringLiteral("actionsSlot"), unquote(args.named.value(QStringLiteral("actions"))));
        }
        if (args.named.contains(QStringLiteral("content"))) {
            p.insert(QStringLiteral("contentSlot"), unquote(args.named.value(QStringLiteral("content"))));
        }
        style.presentations.insert(key, p);
        return true;
    }

    addWarning(diagnostics, nodeId, DiagnosticCodes::kUnknownModifier,
        QStringLiteral("Unknown Qt Quick style modifier '%1'.").arg(modName));
    return false;
}

} // namespace

QVariantMap FyreQtStyle::toVariantMap(const QString& resolvedFontFamilyOverride) const {
    const QString effectiveFontFamily = !resolvedFontFamilyOverride.isEmpty()
        ? resolvedFontFamilyOverride
        : fontFamily;

    return QVariantMap{
        {QStringLiteral("hasColor"), !color.isEmpty()},
        {QStringLiteral("color"), color},
        {QStringLiteral("hasBackground"), !background.isEmpty()},
        {QStringLiteral("background"), background},
        {QStringLiteral("hasBorder"), borderWidth >= 0.0 || !borderColor.isEmpty()},
        {QStringLiteral("borderColor"), borderColor},
        {QStringLiteral("borderWidth"), borderWidth >= 0.0 ? borderWidth : 0.0},
        {QStringLiteral("hasRadius"), radius >= 0.0},
        {QStringLiteral("radius"), radius >= 0.0 ? radius : 0.0},
        {QStringLiteral("hasPadding"), hasPadding()},
        {QStringLiteral("padTop"), padTop >= 0.0 ? padTop : 0.0},
        {QStringLiteral("padRight"), padRight >= 0.0 ? padRight : 0.0},
        {QStringLiteral("padBottom"), padBottom >= 0.0 ? padBottom : 0.0},
        {QStringLiteral("padLeft"), padLeft >= 0.0 ? padLeft : 0.0},
        {QStringLiteral("hasMargins"), hasMargins()},
        {QStringLiteral("marginTop"), marginTop >= 0.0 ? marginTop : 0.0},
        {QStringLiteral("marginRight"), marginRight >= 0.0 ? marginRight : 0.0},
        {QStringLiteral("marginBottom"), marginBottom >= 0.0 ? marginBottom : 0.0},
        {QStringLiteral("marginLeft"), marginLeft >= 0.0 ? marginLeft : 0.0},
        {QStringLiteral("hasOpacity"), opacity >= 0.0},
        {QStringLiteral("opacity"), opacity >= 0.0 ? opacity : 1.0},
        {QStringLiteral("hasScale"), scale >= 0.0},
        {QStringLiteral("scale"), scale >= 0.0 ? scale : 1.0},
        {QStringLiteral("hasRotation"), hasRotation},
        {QStringLiteral("rotation"), hasRotation ? rotation : 0.0},
        {QStringLiteral("hasOffset"), hasOffset},
        {QStringLiteral("offsetX"), offsetX},
        {QStringLiteral("offsetY"), offsetY},
        {QStringLiteral("hasZIndex"), hasZIndex},
        {QStringLiteral("zIndex"), zIndex},
        {QStringLiteral("hasWidth"), width >= 0.0},
        {QStringLiteral("width"), width >= 0.0 ? width : 0.0},
        {QStringLiteral("hasHeight"), height >= 0.0},
        {QStringLiteral("height"), height >= 0.0 ? height : 0.0},
        {QStringLiteral("minWidth"), minWidth >= 0.0 ? minWidth : -1.0},
        {QStringLiteral("minHeight"), minHeight >= 0.0 ? minHeight : -1.0},
        {QStringLiteral("maxWidth"), maxWidth >= 0.0 ? maxWidth : -1.0},
        {QStringLiteral("maxHeight"), maxHeight >= 0.0 ? maxHeight : -1.0},
        {QStringLiteral("hasFillWidth"), fillWidth.has_value()},
        {QStringLiteral("fillWidth"), fillWidth.value_or(false)},
        {QStringLiteral("hasFillHeight"), fillHeight.has_value()},
        {QStringLiteral("fillHeight"), fillHeight.value_or(false)},
        {QStringLiteral("hasFontSize"), fontSize > 0.0},
        {QStringLiteral("fontSize"), fontSize > 0.0 ? fontSize : 14.0},
        {QStringLiteral("hasFontWeight"), fontWeight > 0},
        {QStringLiteral("fontWeight"), fontWeight > 0 ? fontWeight : static_cast<int>(QFont::Normal)},
        {QStringLiteral("hasFontFamily"), !effectiveFontFamily.isEmpty()},
        {QStringLiteral("fontFamily"), effectiveFontFamily},
        {QStringLiteral("fontItalic"), fontItalic.value_or(false)},
        {QStringLiteral("fontMono"), fontMono.value_or(false)},
        {QStringLiteral("fontUnderline"), underline.value_or(false)},
        {QStringLiteral("fontStrikethrough"), strikethrough.value_or(false)},
        {QStringLiteral("hasLineLimit"), lineLimit > 0},
        {QStringLiteral("lineLimit"), lineLimit > 0 ? lineLimit : 0},
        {QStringLiteral("hasKerning"), hasKerning},
        {QStringLiteral("kerning"), kerning},
        {QStringLiteral("resizable"), resizable.value_or(false)},
        {QStringLiteral("contentMode"), contentMode},
        {QStringLiteral("hasFillColor"), !fillColor.isEmpty()},
        {QStringLiteral("fillColor"), fillColor},
        {QStringLiteral("hasStroke"), !strokeColor.isEmpty() || strokeWidth >= 0.0},
        {QStringLiteral("strokeColor"), strokeColor},
        {QStringLiteral("strokeWidth"), strokeWidth >= 0.0 ? strokeWidth : 0.0},
        {QStringLiteral("hasStrokeBorder"), !strokeBorderColor.isEmpty() || strokeBorderWidth >= 0.0},
        {QStringLiteral("strokeBorderColor"), strokeBorderColor},
        {QStringLiteral("strokeBorderWidth"), strokeBorderWidth >= 0.0 ? strokeBorderWidth : 0.0},
        {QStringLiteral("hasTrim"), hasTrim},
        {QStringLiteral("trimFrom"), trimFrom},
        {QStringLiteral("trimTo"), trimTo},
        {QStringLiteral("clip"), clip.value_or(false)},
        {QStringLiteral("visible"), visible.value_or(true)},
        {QStringLiteral("alignment"), alignment},
        {QStringLiteral("hasSpacing"), spacing >= 0.0},
        {QStringLiteral("spacing"), spacing >= 0.0 ? spacing : -1.0},
        {QStringLiteral("elevation"), elevation >= 0.0 ? elevation : 0.0},
        {QStringLiteral("events"), eventHandlers},
        {QStringLiteral("presentations"), presentations},
        {QStringLiteral("custom"), customProperties},
    };
}

void FyreQtStyleParser::registerCustomModifier(
    const QString& name,
    CustomModifierHandler handler,
    ModifierContext context) {
    const QString trimmed = name.trimmed();
    const QString norm = normalizeModifierName(trimmed);
    if (norm.isEmpty() || !handler) {
        return;
    }
    auto& st = parserState();
    QMutexLocker locker(&st.mutex);
    st.customModifiers.insert(norm, CustomModifierEntry{trimmed, context, std::move(handler)});
    ++st.generation;
    st.lruOrder.clear();
    st.lruIndex.clear();
}

bool FyreQtStyleParser::unregisterCustomModifier(const QString& name) {
    const QString norm = normalizeModifierName(name);
    auto& st = parserState();
    QMutexLocker locker(&st.mutex);
    if (st.customModifiers.remove(norm) > 0) {
        ++st.generation;
        st.lruOrder.clear();
        st.lruIndex.clear();
        return true;
    }
    return false;
}

bool FyreQtStyleParser::hasModifier(QStringView name) {
    const QString norm = normalizeModifierName(name);
    if (builtInModifierContexts().contains(norm)) {
        return true;
    }
    auto& st = parserState();
    QMutexLocker locker(&st.mutex);
    return st.customModifiers.contains(norm);
}

QStringList FyreQtStyleParser::registeredModifierNames() {
    QSet<QString> names = {
        QStringLiteral("padding"), QStringLiteral("margin"), QStringLiteral("margins"),
        QStringLiteral("spacing"), QStringLiteral("background"), QStringLiteral("foreground"),
        QStringLiteral("foregroundStyle"), QStringLiteral("color"), QStringLiteral("cornerRadius"),
        QStringLiteral("corner-radius"), QStringLiteral("radius"), QStringLiteral("border"),
        QStringLiteral("borderWidth"), QStringLiteral("borderColor"), QStringLiteral("shadow"),
        QStringLiteral("elevation"), QStringLiteral("opacity"), QStringLiteral("font"),
        QStringLiteral("fontSize"), QStringLiteral("fontWeight"), QStringLiteral("fontFamily"),
        QStringLiteral("fontItalic"), QStringLiteral("fontMono"), QStringLiteral("bold"),
        QStringLiteral("italic"), QStringLiteral("underline"), QStringLiteral("strikethrough"),
        QStringLiteral("lineLimit"), QStringLiteral("kerning"), QStringLiteral("width"),
        QStringLiteral("height"), QStringLiteral("minWidth"), QStringLiteral("maxWidth"),
        QStringLiteral("minHeight"), QStringLiteral("maxHeight"), QStringLiteral("frame"),
        QStringLiteral("alignment"), QStringLiteral("fillWidth"), QStringLiteral("fillHeight"),
        QStringLiteral("clip"), QStringLiteral("clipped"), QStringLiteral("visible"),
        QStringLiteral("scale"), QStringLiteral("scaleEffect"), QStringLiteral("rotation"),
        QStringLiteral("rotationEffect"), QStringLiteral("offset"), QStringLiteral("zIndex"),
        QStringLiteral("resizable"), QStringLiteral("aspectRatio"), QStringLiteral("contentMode"),
        QStringLiteral("fill"), QStringLiteral("stroke"), QStringLiteral("strokeBorder"),
        QStringLiteral("trim"), QStringLiteral("onTapGesture"), QStringLiteral("onLongPressGesture"),
        QStringLiteral("onAppear"), QStringLiteral("onDisappear"), QStringLiteral("onSubmit"),
        QStringLiteral("onHover"), QStringLiteral("refreshable"), QStringLiteral("task"),
        QStringLiteral("sheet"), QStringLiteral("alert"), QStringLiteral("popover"),
        QStringLiteral("fullScreenCover"),
    };
    {
        auto& st = parserState();
        QMutexLocker locker(&st.mutex);
        for (auto it = st.customModifiers.cbegin(); it != st.customModifiers.cend(); ++it) {
            names.insert(it->rawName);
        }
    }
    QStringList out = names.values();
    out.sort(Qt::CaseSensitive);
    return out;
}

bool FyreQtStyleParser::probeModifierSignature(QStringView statement) {
    QString stmt = statement.trimmed().toString();
    if (stmt.isEmpty()) {
        return false;
    }
    if (stmt.startsWith(u'.')) {
        stmt.remove(0, 1);
        stmt = stmt.trimmed();
    }
    if (stmt.endsWith(u';')) {
        stmt.chop(1);
        stmt = stmt.trimmed();
    }
    if (stmt.compare(QLatin1StringView("reset"), Qt::CaseInsensitive) == 0) {
        return true;
    }
    const qsizetype openParen = stmt.indexOf(u'(');
    if (openParen <= 0 || !stmt.endsWith(u')')) {
        return hasModifier(stmt);
    }
    const QString modName = stmt.left(openParen).trimmed();
    const QString norm = normalizeModifierName(modName);
    if (!hasModifier(modName)) {
        return false;
    }
    const QString argText = stmt.mid(openParen + 1, stmt.size() - openParen - 2).trimmed();
    const ParsedModifierCall args = parseModifierCall(modName, argText);
    FyreQtStyle scratch;
    QVector<Diagnostic> probeDiags;
    const bool ok = applySingleModifier(modName, norm, args, scratch, std::nullopt, &probeDiags);
    return ok && probeDiags.isEmpty();
}

QString FyreQtStyleParser::expandAttrCalls(
    QStringView input,
    const QMap<QString, QString>& attributes) {
    if (!input.contains(QLatin1StringView("attr("), Qt::CaseInsensitive)) {
        return input.toString();
    }
    QString out;
    out.reserve(input.size());
    qsizetype i = 0;
    const qsizetype len = input.size();

    while (i < len) {
        const bool boundary = (i == 0 || !isIdentChar(input[i - 1]));
        if (boundary && i + 5 <= len
            && input.mid(i, 5).compare(QLatin1StringView("attr("), Qt::CaseInsensitive) == 0) {
            qsizetype close = i + 5;
            int depth = 1;
            while (close < len && depth > 0) {
                if (input[close] == u'(') ++depth;
                else if (input[close] == u')') --depth;
                if (depth > 0) ++close;
            }
            if (depth == 0) {
                const QString inner = input.mid(i + 5, close - (i + 5)).trimmed().toString();
                const QStringList parts = splitTopLevel(inner, u',');
                const QString attrSpec = parts.isEmpty() ? QString{} : parts[0].trimmed();
                const qsizetype spaceIdx = attrSpec.indexOf(u' ');
                const QString attrName = (spaceIdx > 0) ? attrSpec.left(spaceIdx).trimmed() : attrSpec;
                const QString fallback = (parts.size() >= 2) ? parts[1].trimmed() : QString{};

                if (const auto it = attributes.constFind(attrName); it != attributes.cend() && !it.value().isEmpty()) {
                    out.append(it.value());
                } else {
                    out.append(fallback);
                }
                i = close + 1;
                continue;
            }
        }
        out.append(input[i]);
        ++i;
    }
    return out;
}

QStringList FyreQtStyleParser::parseStatements(QStringView input) {
    QStringList out;
    QString current;
    int parenDepth = 0;
    QChar quote;
    bool escaped = false;

    auto flush = [&]() {
        const QString trimmed = current.trimmed();
        if (!trimmed.isEmpty()) {
            out.append(trimmed);
        }
        current.clear();
    };

    const qsizetype len = input.size();
    for (qsizetype i = 0; i < len; ++i) {
        const QChar ch = input[i];
        if (escaped) {
            current.append(ch);
            escaped = false;
            continue;
        }
        if (!quote.isNull()) {
            current.append(ch);
            if (ch == u'\\') {
                escaped = true;
            } else if (ch == quote) {
                quote = QChar();
            }
            continue;
        }
        if (ch == u'"' || ch == u'\'') {
            quote = ch;
            current.append(ch);
        } else if (ch == u'(') {
            ++parenDepth;
            current.append(ch);
        } else if (ch == u')') {
            if (parenDepth > 0) {
                --parenDepth;
            }
            current.append(ch);
        } else if (ch == u';') {
            parenDepth = 0;
            flush();
        } else if (ch == u'.' && parenDepth == 0) {
            qsizetype next = i + 1;
            while (next < len && input[next].isSpace()) {
                ++next;
            }
            if (next < len && isIdentStart(input[next])) {
                flush();
            } else {
                current.append(ch);
            }
        } else {
            current.append(ch);
        }
    }
    flush();

    return out;
}

FyreQtStyle FyreQtStyleParser::resolveStyle(
    const QStringList& statements,
    std::optional<NodeId> nodeId,
    QVector<Diagnostic>* diagnostics,
    ElementModifierCategory elementCategory,
    const QMap<QString, QString>* elementAttributes) {
    QStringList processed;
    processed.reserve(statements.size());
    qsizetype totalBytes = 0;
    static const QMap<QString, QString> kEmptyAttrs;
    const QMap<QString, QString>& attrsRef = elementAttributes != nullptr ? *elementAttributes : kEmptyAttrs;
    for (const QString& rawStmt : statements) {
        const QString expandedAttr = expandAttrCalls(rawStmt, attrsRef);
        totalBytes += expandedAttr.toUtf8().size();
        processed.append(expandedAttr);
    }

    if (totalBytes > kMaxStyleInputBytes) {
        addWarning(diagnostics, nodeId, DiagnosticCodes::kModifierSyntaxOrBudget,
            QStringLiteral("Style input exceeded 32 KB budget (%1 bytes); style dropped safely.").arg(totalBytes));
        return FyreQtStyle{};
    }

    const QString cacheKeyQ = QString::number(static_cast<int>(elementCategory))
        + QStringLiteral("|")
        + processed.join(QChar(0x1F));
    const std::string cacheKey = cacheKeyQ.toStdString();

    {
        auto& st = parserState();
        QMutexLocker locker(&st.mutex);
        if (const auto it = st.lruIndex.find(cacheKey); it != st.lruIndex.end()) {
            ++st.cacheHits;
            st.lruOrder.splice(st.lruOrder.begin(), st.lruOrder, it->second);
            const CachedStyleValue& cached = it->second->second;
            if (diagnostics != nullptr) {
                for (Diagnostic d : cached.diagnostics) {
                    d.nodeId = nodeId;
                    diagnostics->append(std::move(d));
                }
            }
            return cached.style;
        }
        ++st.cacheMisses;
    }

    FyreQtStyle style;
    QVector<Diagnostic> localDiags;

    QStringList expanded;
    for (const QString& rawStmt : processed) {
        expanded.append(parseStatements(rawStmt));
    }

    if (expanded.size() > kMaxModifiersPerNode) {
        addWarning(&localDiags, nodeId, DiagnosticCodes::kModifierSyntaxOrBudget,
            QStringLiteral("Modifier count (%1) exceeded 128-modifier cap; truncating excess modifiers.")
                .arg(expanded.size()));
        expanded.resize(kMaxModifiersPerNode);
    }

    bool sawGenericViewModifier = false;

    for (const QString& raw : expanded) {
        QString stmt = raw.trimmed();
        if (stmt.isEmpty()) {
            continue;
        }
        if (stmt.endsWith(u';')) {
            stmt.chop(1);
            stmt = stmt.trimmed();
        }
        if (stmt.startsWith(u'.')) {
            stmt.remove(0, 1);
            stmt = stmt.trimmed();
        }

        if (stmt.compare(QLatin1StringView("reset"), Qt::CaseInsensitive) == 0
            || stmt.compare(QLatin1StringView("reset()"), Qt::CaseInsensitive) == 0) {
            style = FyreQtStyle{};
            sawGenericViewModifier = false;
            continue;
        }

        QString modName;
        QString argText;

        const qsizetype openParen = stmt.indexOf(u'(');
        if (openParen > 0) {
            if (!stmt.endsWith(u')')) {
                addWarning(&localDiags, nodeId, DiagnosticCodes::kModifierSyntaxOrBudget,
                    QStringLiteral("Malformed modifier statement '%1' (missing closing parenthesis).").arg(stmt));
                continue;
            }
            modName = stmt.left(openParen).trimmed();
            argText = stmt.mid(openParen + 1, stmt.size() - openParen - 2).trimmed();
        } else {
            const qsizetype colon = stmt.indexOf(u':');
            if (colon > 0) {
                modName = stmt.left(colon).trimmed();
                argText = stmt.mid(colon + 1).trimmed();
            } else {
                addWarning(&localDiags, nodeId, DiagnosticCodes::kModifierSyntaxOrBudget,
                    QStringLiteral("Malformed modifier statement '%1'.").arg(stmt));
                continue;
            }
        }

        const QString norm = normalizeModifierName(modName);

        ModifierContext modCtx = ModifierContext::View;
        bool knownContext = false;
        if (const auto custom = lookupCustomModifier(norm); custom.has_value()) {
            modCtx = custom->context;
            knownContext = true;
        } else if (const auto it = builtInModifierContexts().constFind(norm); it != builtInModifierContexts().cend()) {
            modCtx = it.value();
            knownContext = true;
        }

        if (knownContext && elementCategory != ElementModifierCategory::Generic) {
            if (isContextSpecificForElement(modCtx, elementCategory)) {
                if (sawGenericViewModifier) {
                    addWarning(&localDiags, nodeId, DiagnosticCodes::kModifierContextOrder,
                        QStringLiteral("Context-specific modifier '%1()' appeared after generic view modifier (VSS §11).")
                            .arg(modName));
                }
            } else if (modCtx == ModifierContext::View
                && !(elementCategory == ElementModifierCategory::Text && preservesTextContext(norm))) {
                sawGenericViewModifier = true;
            }
        }

        const ParsedModifierCall args = parseModifierCall(modName, argText);
        (void)applySingleModifier(modName, norm, args, style, nodeId, &localDiags);
    }

    {
        auto& st = parserState();
        QMutexLocker locker(&st.mutex);
        if (const auto existing = st.lruIndex.find(cacheKey); existing != st.lruIndex.end()) {
            existing->second->second = CachedStyleValue{style, localDiags};
            st.lruOrder.splice(st.lruOrder.begin(), st.lruOrder, existing->second);
        } else {
            if (st.lruOrder.size() >= kMaxCacheEntries) {
                const auto& oldest = st.lruOrder.back();
                st.lruIndex.erase(oldest.first);
                st.lruOrder.pop_back();
            }
            st.lruOrder.emplace_front(cacheKey, CachedStyleValue{style, localDiags});
            st.lruIndex.emplace(cacheKey, st.lruOrder.begin());
        }
    }

    if (diagnostics != nullptr) {
        diagnostics->append(localDiags);
    }
    return style;
}

FyreQtStyle FyreQtStyleParser::resolveStyleString(
    QStringView input,
    std::optional<NodeId> nodeId,
    QVector<Diagnostic>* diagnostics,
    ElementModifierCategory elementCategory,
    const QMap<QString, QString>* elementAttributes) {
    return resolveStyle({input.toString()}, nodeId, diagnostics, elementCategory, elementAttributes);
}

quint64 FyreQtStyleParser::cacheHits() {
    auto& st = parserState();
    QMutexLocker locker(&st.mutex);
    return st.cacheHits;
}

quint64 FyreQtStyleParser::cacheMisses() {
    auto& st = parserState();
    QMutexLocker locker(&st.mutex);
    return st.cacheMisses;
}

std::size_t FyreQtStyleParser::cacheSize() {
    auto& st = parserState();
    QMutexLocker locker(&st.mutex);
    return st.lruOrder.size();
}

quint64 FyreQtStyleParser::cacheGeneration() {
    auto& st = parserState();
    QMutexLocker locker(&st.mutex);
    return st.generation;
}

void FyreQtStyleParser::clearCache() {
    auto& st = parserState();
    QMutexLocker locker(&st.mutex);
    st.lruOrder.clear();
    st.lruIndex.clear();
    st.cacheHits = 0;
    st.cacheMisses = 0;
}

} // namespace fyre::qt
