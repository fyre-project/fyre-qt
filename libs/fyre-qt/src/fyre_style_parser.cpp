#include "fyre/qt/fyre_style_parser.h"

#include <QColor>
#include <QFont>
#include <QRegularExpression>

#include <algorithm>
#include <cmath>

namespace fyre::qt {

namespace {

using fyre::bridge::Diagnostic;
using fyre::bridge::DiagnosticSeverity;
using fyre::bridge::NodeId;

bool isIdentStart(QChar ch) {
    return ch.isLetter() || ch == u'_';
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
    const QString& code,
    const QString& message) {
    if (diagnostics != nullptr) {
        diagnostics->append(Diagnostic{DiagnosticSeverity::Warning, code, message, nodeId});
    }
}

std::optional<double> parseNumber(QStringView raw) {
    QString s = unquote(raw).trimmed();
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
    if (!ok || !std::isfinite(val)) {
        return std::nullopt;
    }
    return val;
}

std::optional<bool> parseBool(QStringView raw) {
    const QString s = unquote(raw).trimmed().toLower();
    if (s == QLatin1StringView("true") || s == QLatin1StringView("1") || s == QLatin1StringView("yes")) {
        return true;
    }
    if (s == QLatin1StringView("false") || s == QLatin1StringView("0") || s == QLatin1StringView("no")) {
        return false;
    }
    return std::nullopt;
}

std::optional<QString> parseColor(QStringView raw) {
    const QString s = unquote(raw).trimmed();
    if (s.isEmpty()) {
        return std::nullopt;
    }
    if (s.compare(QLatin1StringView("transparent"), Qt::CaseInsensitive) == 0) {
        return QStringLiteral("transparent");
    }

    // Handle rgba(r, g, b, a) / rgb(r, g, b)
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
    const QString s = unquote(raw).trimmed().toLower();
    if (s == QLatin1StringView("thin")) {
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
    if (s == QLatin1StringView("extrabold") || s == QLatin1StringView("extra-bold")) {
        return static_cast<int>(QFont::ExtraBold);
    }
    if (s == QLatin1StringView("black") || s == QLatin1StringView("heavy")) {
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

struct ParsedArgs {
    QStringList positional;
    QMap<QString, QString> named;
};

ParsedArgs parseModifierArgs(QStringView argText) {
    ParsedArgs out;
    const QStringList parts = splitTopLevel(argText, u',');
    for (const QString& part : parts) {
        if (part.isEmpty()) {
            continue;
        }
        // Check for top-level '=' (named parameter like width=1 or horizontal=14)
        int parenDepth = 0;
        QChar quote;
        bool escaped = false;
        qsizetype eqPos = -1;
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
            } else if (ch == u'=' && parenDepth == 0) {
                eqPos = i;
                break;
            }
        }

        if (eqPos > 0) {
            const QString key = part.left(eqPos).trimmed().toLower();
            const QString val = part.mid(eqPos + 1).trimmed();
            out.named.insert(key, val);
        } else {
            out.positional.append(part);
        }
    }
    return out;
}

bool applyEdgeInsets(
    const ParsedArgs& args,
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
            const auto v = parseNumber(args.positional[0]);
            if (!v.has_value() || *v < 0.0) {
                addWarning(diagnostics, nodeId, QStringLiteral("QT_STYLE_INVALID_VALUE"),
                    QStringLiteral("Invalid numeric value '%1' in %2().").arg(args.positional[0], modName));
                return false;
            }
            top = right = bottom = left = *v;
            appliedAny = true;
        } else if (args.positional.size() == 2) {
            const auto v = parseNumber(args.positional[0]);
            const auto h = parseNumber(args.positional[1]);
            if (!v.has_value() || !h.has_value() || *v < 0.0 || *h < 0.0) {
                addWarning(diagnostics, nodeId, QStringLiteral("QT_STYLE_INVALID_VALUE"),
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
                addWarning(diagnostics, nodeId, QStringLiteral("QT_STYLE_INVALID_VALUE"),
                    QStringLiteral("Invalid 4-side values in %1().").arg(modName));
                return false;
            }
            top = *t;
            right = *r;
            bottom = *b;
            left = *l;
            appliedAny = true;
        } else {
            addWarning(diagnostics, nodeId, QStringLiteral("QT_STYLE_INVALID_VALUE"),
                QStringLiteral("Unexpected positional argument count in %1().").arg(modName));
            return false;
        }
    }

    for (auto it = args.named.cbegin(); it != args.named.cend(); ++it) {
        const auto val = parseNumber(it.value());
        if (!val.has_value() || *val < 0.0) {
            addWarning(diagnostics, nodeId, QStringLiteral("QT_STYLE_INVALID_VALUE"),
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
            addWarning(diagnostics, nodeId, QStringLiteral("QT_STYLE_INVALID_VALUE"),
                QStringLiteral("Unknown named parameter '%1' in %2().").arg(it.key(), modName));
        }
    }

    if (!appliedAny) {
        addWarning(diagnostics, nodeId, QStringLiteral("QT_STYLE_INVALID_VALUE"),
            QStringLiteral("Missing arguments in %1().").arg(modName));
    }
    return appliedAny;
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
        {QStringLiteral("clip"), clip.value_or(false)},
        {QStringLiteral("visible"), visible.value_or(true)},
        {QStringLiteral("alignment"), alignment},
        {QStringLiteral("hasSpacing"), spacing >= 0.0},
        {QStringLiteral("spacing"), spacing >= 0.0 ? spacing : -1.0},
        {QStringLiteral("elevation"), elevation >= 0.0 ? elevation : 0.0},
    };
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
            // Split chained .modifier(...) calls when followed by an identifier start.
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
    QVector<Diagnostic>* diagnostics) {
    FyreQtStyle style;

    // Expand any dot-chained or semicolon-grouped statements first.
    QStringList expanded;
    for (const QString& rawStmt : statements) {
        expanded.append(parseStatements(rawStmt));
    }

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
            continue;
        }

        QString modName;
        QString argText;

        const qsizetype openParen = stmt.indexOf(u'(');
        if (openParen > 0) {
            if (!stmt.endsWith(u')')) {
                addWarning(diagnostics, nodeId, QStringLiteral("QT_STYLE_SYNTAX_ERROR"),
                    QStringLiteral("Malformed modifier statement '%1' (missing closing parenthesis).").arg(stmt));
                continue;
            }
            modName = stmt.left(openParen).trimmed();
            argText = stmt.mid(openParen + 1, stmt.size() - openParen - 2).trimmed();
        } else {
            // Graceful support for `key: value` syntax if emitted.
            const qsizetype colon = stmt.indexOf(u':');
            if (colon > 0) {
                modName = stmt.left(colon).trimmed();
                argText = stmt.mid(colon + 1).trimmed();
            } else {
                addWarning(diagnostics, nodeId, QStringLiteral("QT_STYLE_SYNTAX_ERROR"),
                    QStringLiteral("Malformed modifier statement '%1'.").arg(stmt));
                continue;
            }
        }

        const QString norm = normalizeModifierName(modName);
        const ParsedArgs args = parseModifierArgs(argText);

        auto firstArg = [&]() -> QString {
            if (!args.positional.isEmpty()) {
                return args.positional.first();
            }
            if (!args.named.isEmpty()) {
                return args.named.cbegin().value();
            }
            return argText;
        };

        if (norm == QLatin1StringView("color") || norm == QLatin1StringView("foreground")) {
            if (const auto c = parseColor(firstArg()); c.has_value()) {
                style.color = *c;
            } else {
                addWarning(diagnostics, nodeId, QStringLiteral("QT_STYLE_INVALID_VALUE"),
                    QStringLiteral("Invalid color value '%1' in %2().").arg(firstArg(), modName));
            }
        } else if (norm == QLatin1StringView("background")) {
            if (const auto c = parseColor(firstArg()); c.has_value()) {
                style.background = *c;
            } else {
                addWarning(diagnostics, nodeId, QStringLiteral("QT_STYLE_INVALID_VALUE"),
                    QStringLiteral("Invalid background color '%1'.").arg(firstArg()));
            }
        } else if (norm == QLatin1StringView("border")) {
            bool any = false;
            if (args.named.contains(QStringLiteral("width"))) {
                if (const auto w = parseNumber(args.named.value(QStringLiteral("width"))); w.has_value() && *w >= 0.0) {
                    style.borderWidth = *w;
                    any = true;
                } else {
                    addWarning(diagnostics, nodeId, QStringLiteral("QT_STYLE_INVALID_VALUE"),
                        QStringLiteral("Invalid border width '%1'.").arg(args.named.value(QStringLiteral("width"))));
                }
            }
            if (args.named.contains(QStringLiteral("color"))) {
                if (const auto c = parseColor(args.named.value(QStringLiteral("color"))); c.has_value()) {
                    style.borderColor = *c;
                    any = true;
                } else {
                    addWarning(diagnostics, nodeId, QStringLiteral("QT_STYLE_INVALID_VALUE"),
                        QStringLiteral("Invalid border color '%1'.").arg(args.named.value(QStringLiteral("color"))));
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
                    addWarning(diagnostics, nodeId, QStringLiteral("QT_STYLE_INVALID_VALUE"),
                        QStringLiteral("Invalid border argument '%1'.").arg(pos));
                }
            }
            if (any && style.borderWidth < 0.0) {
                style.borderWidth = 1.0;
            }
            if (!any) {
                addWarning(diagnostics, nodeId, QStringLiteral("QT_STYLE_INVALID_VALUE"),
                    QStringLiteral("Empty border() modifier."));
            }
        } else if (norm == QLatin1StringView("borderwidth")) {
            if (const auto w = parseNumber(firstArg()); w.has_value() && *w >= 0.0) {
                style.borderWidth = *w;
            } else {
                addWarning(diagnostics, nodeId, QStringLiteral("QT_STYLE_INVALID_VALUE"),
                    QStringLiteral("Invalid borderWidth '%1'.").arg(firstArg()));
            }
        } else if (norm == QLatin1StringView("bordercolor")) {
            if (const auto c = parseColor(firstArg()); c.has_value()) {
                style.borderColor = *c;
            } else {
                addWarning(diagnostics, nodeId, QStringLiteral("QT_STYLE_INVALID_VALUE"),
                    QStringLiteral("Invalid borderColor '%1'.").arg(firstArg()));
            }
        } else if (norm == QLatin1StringView("radius") || norm == QLatin1StringView("cornerradius")) {
            if (const auto r = parseNumber(firstArg()); r.has_value() && *r >= 0.0) {
                style.radius = *r;
            } else {
                addWarning(diagnostics, nodeId, QStringLiteral("QT_STYLE_INVALID_VALUE"),
                    QStringLiteral("Invalid radius '%1'.").arg(firstArg()));
            }
        } else if (norm == QLatin1StringView("padding")) {
            applyEdgeInsets(args, style.padTop, style.padRight, style.padBottom, style.padLeft,
                modName, nodeId, diagnostics);
        } else if (norm == QLatin1StringView("margins") || norm == QLatin1StringView("margin")) {
            applyEdgeInsets(args, style.marginTop, style.marginRight, style.marginBottom, style.marginLeft,
                modName, nodeId, diagnostics);
        } else if (norm == QLatin1StringView("opacity")) {
            if (const auto o = parseNumber(firstArg()); o.has_value() && *o >= 0.0 && *o <= 1.0) {
                style.opacity = *o;
            } else {
                addWarning(diagnostics, nodeId, QStringLiteral("QT_STYLE_INVALID_VALUE"),
                    QStringLiteral("Invalid opacity '%1' (expected 0.0..1.0).").arg(firstArg()));
            }
        } else if (norm == QLatin1StringView("scale")) {
            if (const auto s = parseNumber(firstArg()); s.has_value() && *s >= 0.0) {
                style.scale = *s;
            } else {
                addWarning(diagnostics, nodeId, QStringLiteral("QT_STYLE_INVALID_VALUE"),
                    QStringLiteral("Invalid scale '%1'.").arg(firstArg()));
            }
        } else if (norm == QLatin1StringView("rotation")) {
            if (const auto r = parseNumber(firstArg()); r.has_value()) {
                style.rotation = *r;
                style.hasRotation = true;
            } else {
                addWarning(diagnostics, nodeId, QStringLiteral("QT_STYLE_INVALID_VALUE"),
                    QStringLiteral("Invalid rotation '%1'.").arg(firstArg()));
            }
        } else if (norm == QLatin1StringView("width")) {
            if (const auto w = parseNumber(firstArg()); w.has_value() && *w >= 0.0) {
                style.width = *w;
            } else {
                addWarning(diagnostics, nodeId, QStringLiteral("QT_STYLE_INVALID_VALUE"),
                    QStringLiteral("Invalid width '%1'.").arg(firstArg()));
            }
        } else if (norm == QLatin1StringView("height")) {
            if (const auto h = parseNumber(firstArg()); h.has_value() && *h >= 0.0) {
                style.height = *h;
            } else {
                addWarning(diagnostics, nodeId, QStringLiteral("QT_STYLE_INVALID_VALUE"),
                    QStringLiteral("Invalid height '%1'.").arg(firstArg()));
            }
        } else if (norm == QLatin1StringView("minwidth")) {
            if (const auto w = parseNumber(firstArg()); w.has_value() && *w >= 0.0) {
                style.minWidth = *w;
            } else {
                addWarning(diagnostics, nodeId, QStringLiteral("QT_STYLE_INVALID_VALUE"),
                    QStringLiteral("Invalid minWidth '%1'.").arg(firstArg()));
            }
        } else if (norm == QLatin1StringView("minheight")) {
            if (const auto h = parseNumber(firstArg()); h.has_value() && *h >= 0.0) {
                style.minHeight = *h;
            } else {
                addWarning(diagnostics, nodeId, QStringLiteral("QT_STYLE_INVALID_VALUE"),
                    QStringLiteral("Invalid minHeight '%1'.").arg(firstArg()));
            }
        } else if (norm == QLatin1StringView("maxwidth")) {
            if (const auto w = parseNumber(firstArg()); w.has_value() && *w >= 0.0) {
                style.maxWidth = *w;
            } else {
                addWarning(diagnostics, nodeId, QStringLiteral("QT_STYLE_INVALID_VALUE"),
                    QStringLiteral("Invalid maxWidth '%1'.").arg(firstArg()));
            }
        } else if (norm == QLatin1StringView("maxheight")) {
            if (const auto h = parseNumber(firstArg()); h.has_value() && *h >= 0.0) {
                style.maxHeight = *h;
            } else {
                addWarning(diagnostics, nodeId, QStringLiteral("QT_STYLE_INVALID_VALUE"),
                    QStringLiteral("Invalid maxHeight '%1'.").arg(firstArg()));
            }
        } else if (norm == QLatin1StringView("fillwidth")) {
            if (argText.isEmpty()) {
                style.fillWidth = true;
            } else if (const auto b = parseBool(firstArg()); b.has_value()) {
                style.fillWidth = *b;
            } else {
                addWarning(diagnostics, nodeId, QStringLiteral("QT_STYLE_INVALID_VALUE"),
                    QStringLiteral("Invalid boolean '%1' in fillWidth().").arg(firstArg()));
            }
        } else if (norm == QLatin1StringView("fillheight")) {
            if (argText.isEmpty()) {
                style.fillHeight = true;
            } else if (const auto b = parseBool(firstArg()); b.has_value()) {
                style.fillHeight = *b;
            } else {
                addWarning(diagnostics, nodeId, QStringLiteral("QT_STYLE_INVALID_VALUE"),
                    QStringLiteral("Invalid boolean '%1' in fillHeight().").arg(firstArg()));
            }
        } else if (norm == QLatin1StringView("fontsize")) {
            if (const auto sz = parseNumber(firstArg()); sz.has_value() && *sz > 0.0) {
                style.fontSize = *sz;
            } else {
                addWarning(diagnostics, nodeId, QStringLiteral("QT_STYLE_INVALID_VALUE"),
                    QStringLiteral("Invalid fontSize '%1'.").arg(firstArg()));
            }
        } else if (norm == QLatin1StringView("fontweight")) {
            if (const auto w = parseFontWeight(firstArg()); w.has_value()) {
                style.fontWeight = *w;
            } else {
                addWarning(diagnostics, nodeId, QStringLiteral("QT_STYLE_INVALID_VALUE"),
                    QStringLiteral("Invalid fontWeight '%1'.").arg(firstArg()));
            }
        } else if (norm == QLatin1StringView("fontfamily")) {
            const QString fam = unquote(firstArg()).trimmed();
            if (!fam.isEmpty()) {
                style.fontFamily = fam;
            } else {
                addWarning(diagnostics, nodeId, QStringLiteral("QT_STYLE_INVALID_VALUE"),
                    QStringLiteral("Empty fontFamily()."));
            }
        } else if (norm == QLatin1StringView("fontitalic")) {
            if (argText.isEmpty()) {
                style.fontItalic = true;
            } else if (const auto b = parseBool(firstArg()); b.has_value()) {
                style.fontItalic = *b;
            } else {
                addWarning(diagnostics, nodeId, QStringLiteral("QT_STYLE_INVALID_VALUE"),
                    QStringLiteral("Invalid boolean '%1' in fontItalic().").arg(firstArg()));
            }
        } else if (norm == QLatin1StringView("fontmono")) {
            if (argText.isEmpty()) {
                style.fontMono = true;
            } else if (const auto b = parseBool(firstArg()); b.has_value()) {
                style.fontMono = *b;
            } else {
                addWarning(diagnostics, nodeId, QStringLiteral("QT_STYLE_INVALID_VALUE"),
                    QStringLiteral("Invalid boolean '%1' in fontMono().").arg(firstArg()));
            }
        } else if (norm == QLatin1StringView("clip")) {
            if (argText.isEmpty()) {
                style.clip = true;
            } else if (const auto b = parseBool(firstArg()); b.has_value()) {
                style.clip = *b;
            } else {
                addWarning(diagnostics, nodeId, QStringLiteral("QT_STYLE_INVALID_VALUE"),
                    QStringLiteral("Invalid boolean '%1' in clip().").arg(firstArg()));
            }
        } else if (norm == QLatin1StringView("visible")) {
            if (const auto b = parseBool(firstArg()); b.has_value()) {
                style.visible = *b;
            } else {
                addWarning(diagnostics, nodeId, QStringLiteral("QT_STYLE_INVALID_VALUE"),
                    QStringLiteral("Invalid boolean '%1' in visible().").arg(firstArg()));
            }
        } else if (norm == QLatin1StringView("alignment")) {
            const QString align = unquote(firstArg()).trimmed().toLower();
            if (align == QLatin1StringView("center")
                || align == QLatin1StringView("left")
                || align == QLatin1StringView("leading")
                || align == QLatin1StringView("right")
                || align == QLatin1StringView("trailing")
                || align == QLatin1StringView("top")
                || align == QLatin1StringView("bottom")) {
                if (align == QLatin1StringView("leading")) {
                    style.alignment = QStringLiteral("left");
                } else if (align == QLatin1StringView("trailing")) {
                    style.alignment = QStringLiteral("right");
                } else {
                    style.alignment = align;
                }
            } else {
                addWarning(diagnostics, nodeId, QStringLiteral("QT_STYLE_INVALID_VALUE"),
                    QStringLiteral("Unknown alignment '%1'.").arg(firstArg()));
            }
        } else if (norm == QLatin1StringView("spacing")) {
            if (const auto sp = parseNumber(firstArg()); sp.has_value() && *sp >= 0.0) {
                style.spacing = *sp;
            } else {
                addWarning(diagnostics, nodeId, QStringLiteral("QT_STYLE_INVALID_VALUE"),
                    QStringLiteral("Invalid spacing '%1'.").arg(firstArg()));
            }
        } else if (norm == QLatin1StringView("elevation") || norm == QLatin1StringView("shadow")) {
            if (const auto el = parseNumber(firstArg()); el.has_value() && *el >= 0.0) {
                style.elevation = *el;
            } else {
                addWarning(diagnostics, nodeId, QStringLiteral("QT_STYLE_INVALID_VALUE"),
                    QStringLiteral("Invalid elevation '%1'.").arg(firstArg()));
            }
        } else {
            addWarning(diagnostics, nodeId, QStringLiteral("QT_STYLE_UNKNOWN_MODIFIER"),
                QStringLiteral("Unknown Qt Quick style modifier '%1'.").arg(modName));
        }
    }

    return style;
}

FyreQtStyle FyreQtStyleParser::resolveStyleString(
    QStringView input,
    std::optional<NodeId> nodeId,
    QVector<Diagnostic>* diagnostics) {
    return resolveStyle(parseStatements(input), nodeId, diagnostics);
}

} // namespace fyre::qt
