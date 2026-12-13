#include "fyre/bridge/vss.h"

#include <QRegularExpression>

#include <algorithm>
#include <cmath>
#include <limits>

namespace fyre::bridge {

namespace {

bool isIdentChar(QChar ch) {
    return ch.isLetterOrNumber() || ch == u'_' || ch == u'-';
}

bool isIdentStart(QChar ch) {
    return ch.isLetter() || ch == u'_' || ch == u'-';
}

QString unquoteString(QStringView text) {
    const QStringView trimmed = text.trimmed();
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
    QStringList result;
    QString current;
    int parenDepth = 0;
    int bracketDepth = 0;
    QChar activeQuote;
    bool escaped = false;

    for (QChar ch : input) {
        if (escaped) {
            current.append(ch);
            escaped = false;
            continue;
        }
        if (!activeQuote.isNull()) {
            current.append(ch);
            if (ch == u'\\') {
                escaped = true;
            } else if (ch == activeQuote) {
                activeQuote = QChar();
            }
            continue;
        }
        if (ch == u'"' || ch == u'\'') {
            activeQuote = ch;
            current.append(ch);
        } else if (ch == u'(') {
            ++parenDepth;
            current.append(ch);
        } else if (ch == u')') {
            if (parenDepth > 0) {
                --parenDepth;
            }
            current.append(ch);
        } else if (ch == u'[') {
            ++bracketDepth;
            current.append(ch);
        } else if (ch == u']') {
            if (bracketDepth > 0) {
                --bracketDepth;
            }
            current.append(ch);
        } else if (ch == delimiter && parenDepth == 0 && bracketDepth == 0) {
            result.append(current);
            current.clear();
        } else {
            current.append(ch);
        }
    }

    if (!current.isEmpty() || !result.isEmpty()) {
        result.append(current);
    }
    return result;
}

qsizetype findMatchingDelimiter(QStringView text, qsizetype openPos, QChar openChar, QChar closeChar) {
    int depth = 0;
    QChar activeQuote;
    bool escaped = false;

    for (qsizetype i = openPos; i < text.size(); ++i) {
        const QChar ch = text[i];
        if (escaped) {
            escaped = false;
            continue;
        }
        if (!activeQuote.isNull()) {
            if (ch == u'\\') {
                escaped = true;
            } else if (ch == activeQuote) {
                activeQuote = QChar();
            }
            continue;
        }
        if (ch == u'"' || ch == u'\'') {
            activeQuote = ch;
        } else if (ch == openChar) {
            ++depth;
        } else if (ch == closeChar) {
            --depth;
            if (depth == 0) {
                return i;
            }
        }
    }
    return -1;
}

qsizetype findTopLevelChar(QStringView text, QChar target, qsizetype start = 0) {
    int parenDepth = 0;
    int bracketDepth = 0;
    QChar activeQuote;
    bool escaped = false;

    for (qsizetype i = start; i < text.size(); ++i) {
        const QChar ch = text[i];
        if (escaped) {
            escaped = false;
            continue;
        }
        if (!activeQuote.isNull()) {
            if (ch == u'\\') {
                escaped = true;
            } else if (ch == activeQuote) {
                activeQuote = QChar();
            }
            continue;
        }
        if (ch == u'"' || ch == u'\'') {
            activeQuote = ch;
        } else if (ch == u'(') {
            ++parenDepth;
        } else if (ch == u')') {
            if (parenDepth > 0) {
                --parenDepth;
            }
        } else if (ch == u'[') {
            ++bracketDepth;
        } else if (ch == u']') {
            if (bracketDepth > 0) {
                --bracketDepth;
            }
        } else if (ch == target && parenDepth == 0 && bracketDepth == 0) {
            return i;
        }
    }
    return -1;
}

std::optional<double> parseNumericPx(QStringView raw) {
    QString s = raw.trimmed().toString().toLower();
    if (s.endsWith(QLatin1StringView("px"))) {
        s.chop(2);
        s = s.trimmed();
    }
    bool ok = false;
    const double val = s.toDouble(&ok);
    if (!ok || !std::isfinite(val)) {
        return std::nullopt;
    }
    return val;
}

bool compareNumeric(double lhs, QStringView op, double rhs) {
    if (op == u"<") {
        return lhs < rhs;
    }
    if (op == u"<=") {
        return lhs <= rhs;
    }
    if (op == u">") {
        return lhs > rhs;
    }
    if (op == u">=") {
        return lhs >= rhs;
    }
    if (op == u"=") {
        return std::abs(lhs - rhs) < 1e-6;
    }
    return false;
}

std::optional<double> profileNumericFeature(QStringView feature, const ClientProfile& profile) {
    const QString lowered = feature.trimmed().toString().toLower();
    if (lowered == QLatin1StringView("width")) {
        return static_cast<double>(profile.width);
    }
    if (lowered == QLatin1StringView("height")) {
        return static_cast<double>(profile.height);
    }
    if (lowered == QLatin1StringView("scale")) {
        return profile.scale;
    }
    return std::nullopt;
}

bool evaluateMediaFeature(QStringView featureExpr, const ClientProfile& profile) {
    const QString expr = featureExpr.trimmed().toString();
    if (expr.isEmpty()) {
        return false;
    }

    // Range syntax: e.g. "width >= 1024px" or "800px <= width <= 1600px"
    const qsizetype colonPos = expr.indexOf(u':');
    if (colonPos < 0) {
        static const QRegularExpression kDoubleRange(
            QStringLiteral("^\\s*([0-9.]+(?:px)?)\\s*(<=|<|>=|>)\\s*([a-z-]+)\\s*(<=|<|>=|>)\\s*([0-9.]+(?:px)?)\\s*$"),
            QRegularExpression::CaseInsensitiveOption);
        if (const auto match = kDoubleRange.match(expr); match.hasMatch()) {
            const auto leftVal = parseNumericPx(match.capturedView(1));
            const auto featVal = profileNumericFeature(match.capturedView(3), profile);
            const auto rightVal = parseNumericPx(match.capturedView(5));
            if (leftVal.has_value() && featVal.has_value() && rightVal.has_value()) {
                return compareNumeric(*leftVal, match.capturedView(2), *featVal)
                    && compareNumeric(*featVal, match.capturedView(4), *rightVal);
            }
            return false;
        }

        static const QRegularExpression kSingleRange(
            QStringLiteral("^\\s*([a-z-]+)\\s*(<=|<|>=|>|=)\\s*([0-9.]+(?:px)?)\\s*$"),
            QRegularExpression::CaseInsensitiveOption);
        if (const auto match = kSingleRange.match(expr); match.hasMatch()) {
            const auto featVal = profileNumericFeature(match.capturedView(1), profile);
            const auto rhsVal = parseNumericPx(match.capturedView(3));
            if (featVal.has_value() && rhsVal.has_value()) {
                return compareNumeric(*featVal, match.capturedView(2), *rhsVal);
            }
            return false;
        }

        // Boolean feature name without value
        const QString lowered = expr.toLower();
        if (lowered == QLatin1StringView("tiling")) {
            return profile.tiling;
        }
        if (lowered == QLatin1StringView("prefers-reduced-motion")) {
            return profile.reducedMotion;
        }
        return false;
    }

    const QString name = expr.left(colonPos).trimmed().toLower();
    const QString value = unquoteString(QStringView(expr).mid(colonPos + 1)).trimmed().toLower();

    if (name == QLatin1StringView("color-scheme")) {
        return value == toWireString(profile.colorScheme);
    }
    if (name == QLatin1StringView("target")) {
        return value == toWireString(profile.target);
    }
    if (name == QLatin1StringView("compositor")) {
        return value == profile.compositor.trimmed().toLower();
    }
    if (name == QLatin1StringView("theme")) {
        return value == toWireString(profile.theme);
    }
    if (name == QLatin1StringView("tiling")) {
        if (value == QLatin1StringView("true") || value == QLatin1StringView("1")) {
            return profile.tiling;
        }
        if (value == QLatin1StringView("false") || value == QLatin1StringView("0")) {
            return !profile.tiling;
        }
        return false;
    }
    if (name == QLatin1StringView("prefers-reduced-motion")) {
        if (value == QLatin1StringView("reduce") || value == QLatin1StringView("true")) {
            return profile.reducedMotion;
        }
        if (value == QLatin1StringView("no-preference") || value == QLatin1StringView("false")) {
            return !profile.reducedMotion;
        }
        return false;
    }
    if (name == QLatin1StringView("min-width")) {
        const auto px = parseNumericPx(value);
        return px.has_value() && static_cast<double>(profile.width) >= *px;
    }
    if (name == QLatin1StringView("max-width")) {
        const auto px = parseNumericPx(value);
        return px.has_value() && static_cast<double>(profile.width) <= *px;
    }
    if (name == QLatin1StringView("width")) {
        const auto px = parseNumericPx(value);
        return px.has_value() && std::abs(static_cast<double>(profile.width) - *px) < 1e-6;
    }
    if (name == QLatin1StringView("min-height")) {
        const auto px = parseNumericPx(value);
        return px.has_value() && static_cast<double>(profile.height) >= *px;
    }
    if (name == QLatin1StringView("max-height")) {
        const auto px = parseNumericPx(value);
        return px.has_value() && static_cast<double>(profile.height) <= *px;
    }
    if (name == QLatin1StringView("height")) {
        const auto px = parseNumericPx(value);
        return px.has_value() && std::abs(static_cast<double>(profile.height) - *px) < 1e-6;
    }
    if (name == QLatin1StringView("min-scale")) {
        const auto s = parseNumericPx(value);
        return s.has_value() && profile.scale >= *s;
    }
    if (name == QLatin1StringView("max-scale")) {
        const auto s = parseNumericPx(value);
        return s.has_value() && profile.scale <= *s;
    }
    if (name == QLatin1StringView("scale")) {
        const auto s = parseNumericPx(value);
        return s.has_value() && std::abs(profile.scale - *s) < 1e-6;
    }
    if (name == QLatin1StringView("locale")) {
        return value == profile.locale.trimmed().toLower();
    }

    return false;
}

class MediaExprParser {
public:
    MediaExprParser(QStringView input, const ClientProfile& profile)
        : m_input(input)
        , m_profile(profile) {}

    bool parse() {
        skipWs();
        if (atEnd()) {
            return true;
        }
        // Handle CSS Media Queries Level 4 leading "not <media-type> and <condition>"
        // vs "not (<condition>)" cleanly by parsing as boolean expression.
        return parseOr();
    }

private:
    bool atEnd() const { return m_pos >= m_input.size(); }

    void skipWs() {
        while (!atEnd() && m_input[m_pos].isSpace()) {
            ++m_pos;
        }
    }

    bool consumeKeyword(QLatin1StringView kw) {
        skipWs();
        if (m_pos + kw.size() > m_input.size()) {
            return false;
        }
        if (m_input.mid(m_pos, kw.size()).compare(kw, Qt::CaseInsensitive) != 0) {
            return false;
        }
        const qsizetype after = m_pos + kw.size();
        if (after < m_input.size() && (isIdentChar(m_input[after]))) {
            return false;
        }
        m_pos = after;
        return true;
    }

    bool parseOr() {
        bool lhs = parseAnd();
        while (consumeKeyword(QLatin1StringView("or"))) {
            const bool rhs = parseAnd();
            lhs = lhs || rhs;
        }
        return lhs;
    }

    bool parseAnd() {
        bool lhs = parseUnary();
        while (consumeKeyword(QLatin1StringView("and"))) {
            const bool rhs = parseUnary();
            lhs = lhs && rhs;
        }
        return lhs;
    }

    bool parseUnary() {
        skipWs();
        if (consumeKeyword(QLatin1StringView("only"))) {
            return parseUnary();
        }
        if (consumeKeyword(QLatin1StringView("not"))) {
            // Per CSS Media Queries, "not screen and (color-scheme: light)" negates the whole query.
            // Whereas inside parens or before a paren "not (a) and (b)" negates the single factor
            // unless followed by a media type.
            skipWs();
            const qsizetype saved = m_pos;
            if (consumeKeyword(QLatin1StringView("all")) || consumeKeyword(QLatin1StringView("screen"))) {
                bool rest = true;
                while (consumeKeyword(QLatin1StringView("and"))) {
                    rest = rest && parseUnary();
                }
                return !rest;
            }
            if (consumeKeyword(QLatin1StringView("print"))) {
                bool rest = false;
                while (consumeKeyword(QLatin1StringView("and"))) {
                    (void)parseUnary();
                }
                return !rest;
            }
            m_pos = saved;
            return !parseUnary();
        }
        return parsePrimary();
    }

    bool parsePrimary() {
        skipWs();
        if (atEnd()) {
            return false;
        }
        if (m_input[m_pos] == u'(') {
            const qsizetype close = findMatchingDelimiter(m_input, m_pos, u'(', u')');
            if (close < 0) {
                m_pos = m_input.size();
                return false;
            }
            const QStringView inner = m_input.mid(m_pos + 1, close - m_pos - 1).trimmed();
            m_pos = close + 1;

            // Check if inner contains nested parens or boolean keywords ("not ", " and ", " or ")
            const bool isCompound = inner.startsWith(u'(')
                || inner.startsWith(QLatin1StringView("not "), Qt::CaseInsensitive)
                || inner.startsWith(QLatin1StringView("not("), Qt::CaseInsensitive)
                || inner.contains(QLatin1StringView(" and "), Qt::CaseInsensitive)
                || inner.contains(QLatin1StringView(" or "), Qt::CaseInsensitive);
            if (isCompound) {
                MediaExprParser nested(inner, m_profile);
                return nested.parse();
            }
            return evaluateMediaFeature(inner, m_profile);
        }

        if (consumeKeyword(QLatin1StringView("all")) || consumeKeyword(QLatin1StringView("screen"))) {
            return true;
        }
        if (consumeKeyword(QLatin1StringView("print"))) {
            return false;
        }

        // Consume unknown token to avoid infinite loops.
        while (!atEnd() && !m_input[m_pos].isSpace() && m_input[m_pos] != u'(' && m_input[m_pos] != u')') {
            ++m_pos;
        }
        return false;
    }

    QStringView m_input;
    const ClientProfile& m_profile;
    qsizetype m_pos = 0;
};

class SupportsExprParser {
public:
    SupportsExprParser(QStringView input, const DialectCapabilities& caps)
        : m_input(input)
        , m_caps(caps) {}

    bool parse() {
        skipWs();
        if (atEnd()) {
            return false;
        }
        return parseOr();
    }

private:
    bool atEnd() const { return m_pos >= m_input.size(); }

    void skipWs() {
        while (!atEnd() && m_input[m_pos].isSpace()) {
            ++m_pos;
        }
    }

    bool consumeKeyword(QLatin1StringView kw) {
        skipWs();
        if (m_pos + kw.size() > m_input.size()) {
            return false;
        }
        if (m_input.mid(m_pos, kw.size()).compare(kw, Qt::CaseInsensitive) != 0) {
            return false;
        }
        const qsizetype after = m_pos + kw.size();
        if (after < m_input.size() && isIdentChar(m_input[after])) {
            return false;
        }
        m_pos = after;
        return true;
    }

    bool parseOr() {
        bool lhs = parseAnd();
        while (consumeKeyword(QLatin1StringView("or"))) {
            const bool rhs = parseAnd();
            lhs = lhs || rhs;
        }
        return lhs;
    }

    bool parseAnd() {
        bool lhs = parseUnary();
        while (consumeKeyword(QLatin1StringView("and"))) {
            const bool rhs = parseUnary();
            lhs = lhs && rhs;
        }
        return lhs;
    }

    bool parseUnary() {
        skipWs();
        if (consumeKeyword(QLatin1StringView("not"))) {
            return !parseUnary();
        }
        return parsePrimary();
    }

    bool evaluateAtomicCondition(QStringView inner) const {
        const QStringView trimmed = inner.trimmed();
        if (trimmed.isEmpty()) {
            return false;
        }
        const qsizetype colon = findTopLevelChar(trimmed, u':');
        if (colon > 0) {
            const QString prop = trimmed.left(colon).trimmed().toString();
            const QString val = trimmed.mid(colon + 1).trimmed().toString();
            if (val.isEmpty()) {
                return false;
            }
            if (prop.startsWith(QLatin1StringView("--"))) {
                return true;
            }
            return m_caps.hasProperty(prop) || m_caps.hasModifier(prop);
        }
        return m_caps.hasModifier(trimmed)
            || m_caps.hasProperty(trimmed)
            || m_caps.hasFeature(trimmed);
    }

    bool parsePrimary() {
        skipWs();
        if (atEnd()) {
            return false;
        }

        // Functional queries: selector(...), modifier(...), feature(...)
        const qsizetype identStart = m_pos;
        while (!atEnd() && isIdentChar(m_input[m_pos])) {
            ++m_pos;
        }
        if (m_pos > identStart && !atEnd() && m_input[m_pos] == u'(') {
            const QString funcName = m_input.mid(identStart, m_pos - identStart).toString().toLower();
            const qsizetype close = findMatchingDelimiter(m_input, m_pos, u'(', u')');
            if (close < 0) {
                m_pos = m_input.size();
                return false;
            }
            const QStringView arg = m_input.mid(m_pos + 1, close - m_pos - 1).trimmed();
            m_pos = close + 1;

            if (funcName == QLatin1StringView("selector")) {
                const auto parsed = LocalVssParser::parseSelector(arg);
                if (!parsed.has_value()) {
                    return false;
                }
                for (const auto& comp : parsed->compounds) {
                    for (const auto& pc : comp.pseudoClasses) {
                        QString pcName;
                        switch (pc.kind) {
                        case VssPseudoClass::Kind::Root: pcName = QStringLiteral("root"); break;
                        case VssPseudoClass::Kind::Focus: pcName = QStringLiteral("focus"); break;
                        case VssPseudoClass::Kind::Hover: pcName = QStringLiteral("hover"); break;
                        case VssPseudoClass::Kind::Active: pcName = QStringLiteral("active"); break;
                        case VssPseudoClass::Kind::Disabled: pcName = QStringLiteral("disabled"); break;
                        case VssPseudoClass::Kind::Checked: pcName = QStringLiteral("checked"); break;
                        case VssPseudoClass::Kind::FirstChild: pcName = QStringLiteral("first-child"); break;
                        case VssPseudoClass::Kind::LastChild: pcName = QStringLiteral("last-child"); break;
                        case VssPseudoClass::Kind::NthChild: pcName = QStringLiteral("nth-child"); break;
                        }
                        if (!m_caps.hasPseudoClass(pcName)) {
                            return false;
                        }
                    }
                }
                return true;
            }
            if (funcName == QLatin1StringView("modifier")) {
                return m_caps.hasModifier(arg);
            }
            if (funcName == QLatin1StringView("feature")) {
                return m_caps.hasFeature(arg);
            }
            return false;
        }
        m_pos = identStart;

        if (m_input[m_pos] == u'(') {
            const qsizetype close = findMatchingDelimiter(m_input, m_pos, u'(', u')');
            if (close < 0) {
                m_pos = m_input.size();
                return false;
            }
            const QStringView inner = m_input.mid(m_pos + 1, close - m_pos - 1).trimmed();
            m_pos = close + 1;

            const bool isCompound = inner.startsWith(u'(')
                || inner.startsWith(QLatin1StringView("not "), Qt::CaseInsensitive)
                || inner.startsWith(QLatin1StringView("not("), Qt::CaseInsensitive)
                || inner.startsWith(QLatin1StringView("selector("), Qt::CaseInsensitive)
                || inner.startsWith(QLatin1StringView("modifier("), Qt::CaseInsensitive)
                || inner.startsWith(QLatin1StringView("feature("), Qt::CaseInsensitive)
                || inner.contains(QLatin1StringView(" and "), Qt::CaseInsensitive)
                || inner.contains(QLatin1StringView(" or "), Qt::CaseInsensitive);
            if (isCompound) {
                SupportsExprParser nested(inner, m_caps);
                return nested.parse();
            }
            return evaluateAtomicCondition(inner);
        }

        // Consume unknown token safely.
        while (!atEnd() && !m_input[m_pos].isSpace() && m_input[m_pos] != u'(' && m_input[m_pos] != u')') {
            ++m_pos;
        }
        return false;
    }

    QStringView m_input;
    const DialectCapabilities& m_caps;
    qsizetype m_pos = 0;
};

std::optional<VssNthFormula> parseNthFormula(QStringView raw) {
    QString s = raw.trimmed().toString().toLower();
    if (s == QLatin1StringView("odd")) {
        return VssNthFormula{2, 1};
    }
    if (s == QLatin1StringView("even")) {
        return VssNthFormula{2, 0};
    }

    // Remove whitespace inside the formula (e.g. "2n + 1" -> "2n+1")
    QString compact;
    compact.reserve(s.size());
    for (QChar ch : s) {
        if (!ch.isSpace()) {
            compact.append(ch);
        }
    }
    if (compact.isEmpty()) {
        return std::nullopt;
    }

    const qsizetype nPos = compact.indexOf(u'n');
    if (nPos < 0) {
        bool ok = false;
        const int b = compact.toInt(&ok);
        if (!ok) {
            return std::nullopt;
        }
        return VssNthFormula{0, b};
    }

    const QString aPart = compact.left(nPos);
    const QString bPart = compact.mid(nPos + 1);

    int a = 0;
    if (aPart.isEmpty() || aPart == QLatin1StringView("+")) {
        a = 1;
    } else if (aPart == QLatin1StringView("-")) {
        a = -1;
    } else {
        bool ok = false;
        a = aPart.toInt(&ok);
        if (!ok) {
            return std::nullopt;
        }
    }

    int b = 0;
    if (!bPart.isEmpty()) {
        if (bPart.front() != u'+' && bPart.front() != u'-') {
            return std::nullopt;
        }
        bool ok = false;
        b = bPart.toInt(&ok);
        if (!ok) {
            return std::nullopt;
        }
    }

    return VssNthFormula{a, b};
}

QString resolveRelativeUrl(const QString& baseUrl, const QString& importUrl) {
    const QString trimmed = importUrl.trimmed();
    if (trimmed.isEmpty() || trimmed.startsWith(u'/') || trimmed.contains(QStringLiteral("://"))) {
        return trimmed;
    }
    const qsizetype lastSlash = baseUrl.lastIndexOf(u'/');
    if (lastSlash < 0) {
        return trimmed;
    }
    const QString prefix = baseUrl.left(lastSlash + 1);
    QString combined = prefix + trimmed;

    // Normalize "." and ".." path segments for non-scheme paths.
    if (!combined.contains(QStringLiteral("://"))) {
        const bool leadingSlash = combined.startsWith(u'/');
        const QStringList rawParts = combined.split(u'/', Qt::SkipEmptyParts);
        QStringList normalized;
        for (const QString& part : rawParts) {
            if (part == QLatin1StringView(".")) {
                continue;
            }
            if (part == QLatin1StringView("..")) {
                if (!normalized.isEmpty()) {
                    normalized.removeLast();
                }
            } else {
                normalized.append(part);
            }
        }
        combined = (leadingSlash ? QStringLiteral("/") : QString{}) + normalized.join(u'/');
    }
    return combined;
}

QString combineLayerName(const QString& outer, const QString& inner) {
    if (outer.isEmpty()) {
        return inner;
    }
    if (inner.isEmpty()) {
        return outer;
    }
    return outer + u'.' + inner;
}

QStringList expandNestedSelectors(const QStringList& parentSelectors, QStringView childSelectorList) {
    const QStringList childParts = splitTopLevel(childSelectorList, u',');
    if (parentSelectors.isEmpty()) {
        QStringList out;
        for (const QString& part : childParts) {
            const QString trimmed = part.trimmed();
            if (!trimmed.isEmpty()) {
                out.append(trimmed);
            }
        }
        return out;
    }

    QStringList expanded;
    for (const QString& parent : parentSelectors) {
        for (const QString& rawChild : childParts) {
            const QString child = rawChild.trimmed();
            if (child.isEmpty()) {
                continue;
            }
            if (child.contains(u'&')) {
                QString resolved = child;
                resolved.replace(u'&', parent);
                expanded.append(resolved);
            } else {
                expanded.append(parent + u' ' + child);
            }
        }
    }
    return expanded;
}

VssStatement parseSingleStatement(QStringView rawStmt) {
    const QString trimmed = rawStmt.trimmed().toString();
    if (trimmed.compare(QLatin1StringView("reset"), Qt::CaseInsensitive) == 0) {
        return VssStatement::reset();
    }
    if (trimmed.startsWith(QLatin1StringView("--"))) {
        const qsizetype colon = findTopLevelChar(trimmed, u':');
        if (colon > 2) {
            const QString name = trimmed.left(colon).trimmed();
            const QString value = trimmed.mid(colon + 1).trimmed();
            return VssStatement::customProperty(name, value);
        }
    }
    return VssStatement::modifier(trimmed);
}

struct ParserState {
    ParsedVssStylesheet out;
    StylesheetFetcher fetcher;
    QString dialect;
    QSet<QString> activeImports;
    int nextSourceOrder = 1;
    int nextAnonLayer = 0;

    void registerLayer(const QString& layerName) {
        if (!layerName.isEmpty() && !out.layerOrder.contains(layerName)) {
            out.layerOrder.append(layerName);
        }
    }

    void parseFontFaceBlock(
        QStringView body,
        const QStringList& mediaConditions,
        const QStringList& supportsConditions) {
        FontFaceDescriptor desc;
        bool unsafeSrc = false;

        const QStringList decls = splitTopLevel(body, u';');
        for (const QString& rawDecl : decls) {
            const QString decl = rawDecl.trimmed();
            if (decl.isEmpty()) {
                continue;
            }
            const qsizetype colon = findTopLevelChar(decl, u':');
            if (colon <= 0) {
                continue;
            }
            const QString prop = decl.left(colon).trimmed().toLower();
            const QString val = decl.mid(colon + 1).trimmed();

            if (prop == QLatin1StringView("font-family")) {
                desc.family = unquoteString(val);
            } else if (prop == QLatin1StringView("src")) {
                // Extract first url(...) if present, else unquote value.
                QString extracted;
                const qsizetype urlPos = val.indexOf(QLatin1StringView("url("), 0, Qt::CaseInsensitive);
                if (urlPos >= 0) {
                    const qsizetype close = findMatchingDelimiter(val, urlPos + 3, u'(', u')');
                    if (close > urlPos + 3) {
                        extracted = unquoteString(QStringView(val).mid(urlPos + 4, close - (urlPos + 4)));
                    }
                } else {
                    extracted = unquoteString(val);
                }
                if (!isSafeVssUrl(extracted)) {
                    unsafeSrc = true;
                    out.diagnostics.append(Diagnostic{
                        DiagnosticSeverity::Warning,
                        QStringLiteral("VSS_UNSAFE_URL"),
                        QStringLiteral("Rejected unsafe @font-face src URL '%1'.").arg(extracted),
                        std::nullopt,
                    });
                } else {
                    desc.src = extracted;
                }
            } else if (prop == QLatin1StringView("font-weight")) {
                desc.weight = val;
            } else if (prop == QLatin1StringView("font-style")) {
                desc.style = val;
            } else if (prop == QLatin1StringView("font-display")) {
                desc.display = val;
            }
        }

        if (!unsafeSrc && !desc.family.isEmpty()) {
            out.fontFaces.append(VssFontFaceRule{std::move(desc), mediaConditions, supportsConditions});
        }
    }

    void handleImport(
        QStringView importArgs,
        const QString& currentSourceId,
        const QString& activeLayer,
        const QStringList& mediaConditions,
        const QStringList& supportsConditions,
        int importDepth) {
        const QString trimmed = importArgs.trimmed().toString();
        if (trimmed.isEmpty()) {
            return;
        }

        QString url;
        qsizetype restPos = 0;

        if (trimmed.startsWith(QLatin1StringView("url("), Qt::CaseInsensitive)) {
            const qsizetype close = findMatchingDelimiter(trimmed, 3, u'(', u')');
            if (close < 0) {
                out.diagnostics.append(Diagnostic{
                    DiagnosticSeverity::Warning,
                    QStringLiteral("VSS_MALFORMED_IMPORT"),
                    QStringLiteral("Unterminated url(...) in @import."),
                    std::nullopt,
                });
                return;
            }
            url = unquoteString(QStringView(trimmed).mid(4, close - 4));
            restPos = close + 1;
        } else if (trimmed.front() == u'"' || trimmed.front() == u'\'') {
            const QChar quote = trimmed.front();
            qsizetype endQ = -1;
            bool escaped = false;
            for (qsizetype i = 1; i < trimmed.size(); ++i) {
                if (escaped) {
                    escaped = false;
                    continue;
                }
                if (trimmed[i] == u'\\') {
                    escaped = true;
                } else if (trimmed[i] == quote) {
                    endQ = i;
                    break;
                }
            }
            if (endQ < 0) {
                out.diagnostics.append(Diagnostic{
                    DiagnosticSeverity::Warning,
                    QStringLiteral("VSS_MALFORMED_IMPORT"),
                    QStringLiteral("Unterminated string in @import."),
                    std::nullopt,
                });
                return;
            }
            url = unquoteString(QStringView(trimmed).left(endQ + 1));
            restPos = endQ + 1;
        } else {
            return;
        }

        if (!isSafeVssUrl(url)) {
            out.diagnostics.append(Diagnostic{
                DiagnosticSeverity::Warning,
                QStringLiteral("VSS_UNSAFE_URL"),
                QStringLiteral("Rejected unsafe @import URL '%1'.").arg(url),
                std::nullopt,
            });
            return;
        }

        QString importLayer = activeLayer;
        QStringList importMedia = mediaConditions;

        QString remainder = trimmed.mid(restPos).trimmed();
        if (remainder.startsWith(QLatin1StringView("layer("), Qt::CaseInsensitive)) {
            const qsizetype close = findMatchingDelimiter(remainder, 5, u'(', u')');
            if (close > 5) {
                const QString layerArg = remainder.mid(6, close - 6).trimmed();
                importLayer = combineLayerName(activeLayer, layerArg);
                registerLayer(importLayer);
                remainder = remainder.mid(close + 1).trimmed();
            }
        } else if (remainder == QLatin1StringView("layer")
                   || remainder.startsWith(QLatin1StringView("layer "), Qt::CaseInsensitive)) {
            const QString anon = QStringLiteral("__anon_layer_%1").arg(nextAnonLayer++);
            importLayer = combineLayerName(activeLayer, anon);
            registerLayer(importLayer);
            remainder = remainder.mid(5).trimmed();
        }

        if (!remainder.isEmpty()) {
            importMedia.append(remainder);
        }

        const QString resolvedUrl = resolveRelativeUrl(currentSourceId, url);
        if (importDepth >= LocalVssParser::kMaxImportDepth) {
            out.diagnostics.append(Diagnostic{
                DiagnosticSeverity::Warning,
                QStringLiteral("VSS_IMPORT_DEPTH_LIMIT"),
                QStringLiteral("@import max depth (%1) exceeded for '%2'.")
                    .arg(LocalVssParser::kMaxImportDepth)
                    .arg(resolvedUrl),
                std::nullopt,
            });
            return;
        }

        if (activeImports.contains(resolvedUrl)) {
            out.diagnostics.append(Diagnostic{
                DiagnosticSeverity::Warning,
                QStringLiteral("VSS_IMPORT_CYCLE"),
                QStringLiteral("Cyclic @import detected for '%1'.").arg(resolvedUrl),
                std::nullopt,
            });
            return;
        }

        if (!fetcher) {
            out.diagnostics.append(Diagnostic{
                DiagnosticSeverity::Warning,
                QStringLiteral("VSS_IMPORT_NO_FETCHER"),
                QStringLiteral("No stylesheet fetcher configured to resolve @import '%1'.").arg(resolvedUrl),
                std::nullopt,
            });
            return;
        }

        const auto fetched = fetcher(resolvedUrl);
        if (!fetched.has_value()) {
            out.diagnostics.append(Diagnostic{
                DiagnosticSeverity::Warning,
                QStringLiteral("VSS_IMPORT_NOT_FOUND"),
                QStringLiteral("Failed to resolve @import '%1'.").arg(resolvedUrl),
                std::nullopt,
            });
            return;
        }

        const auto ctStatus = classifyStylesheetContentType(fetched->contentType, dialect);
        if (ctStatus == StylesheetContentTypeStatus::DialectMismatch) {
            out.diagnostics.append(Diagnostic{
                DiagnosticSeverity::Info,
                QStringLiteral("VSS_DIALECT_MISMATCH"),
                QStringLiteral("Skipping imported stylesheet '%1' with mismatched Content-Type '%2'.")
                    .arg(resolvedUrl, fetched->contentType),
                std::nullopt,
            });
            return;
        }
        if (ctStatus == StylesheetContentTypeStatus::Unsupported) {
            out.diagnostics.append(Diagnostic{
                DiagnosticSeverity::Warning,
                QStringLiteral("VSS_UNSUPPORTED_CONTENT_TYPE"),
                QStringLiteral("Skipping imported stylesheet '%1' with unsupported Content-Type '%2'.")
                    .arg(resolvedUrl, fetched->contentType),
                std::nullopt,
            });
            return;
        }

        activeImports.insert(resolvedUrl);
        const QString stripped = LocalVssParser::stripCommentsAndBom(fetched->content);
        parseBlock(
            stripped,
            resolvedUrl,
            {},
            importLayer,
            importMedia,
            supportsConditions,
            importDepth + 1,
            0);
        activeImports.remove(resolvedUrl);
    }

    void flushStatements(
        const QStringList& parentSelectors,
        const QString& activeLayer,
        const QStringList& mediaConditions,
        const QStringList& supportsConditions,
        QVector<VssStatement>& pendingStatements) {
        if (pendingStatements.isEmpty() || parentSelectors.isEmpty()) {
            pendingStatements.clear();
            return;
        }
        const int order = nextSourceOrder++;
        for (const QString& selText : parentSelectors) {
            const auto parsedSel = LocalVssParser::parseSelector(selText);
            if (!parsedSel.has_value()) {
                out.diagnostics.append(Diagnostic{
                    DiagnosticSeverity::Warning,
                    QStringLiteral("VSS_INVALID_SELECTOR"),
                    QStringLiteral("Invalid selector '%1'.").arg(selText),
                    std::nullopt,
                });
                continue;
            }
            VssRule rule;
            rule.selector = *parsedSel;
            rule.layerName = activeLayer;
            rule.mediaConditions = mediaConditions;
            rule.supportsConditions = supportsConditions;
            rule.statements = pendingStatements;
            rule.sourceOrder = order;
            out.rules.append(std::move(rule));
        }
        pendingStatements.clear();
    }

    void parseBlock(
        QStringView block,
        const QString& currentSourceId,
        const QStringList& parentSelectors,
        const QString& activeLayer,
        const QStringList& mediaConditions,
        const QStringList& supportsConditions,
        int importDepth,
        int nestingDepth) {
        QVector<VssStatement> pendingStatements;
        qsizetype pos = 0;
        const qsizetype len = block.size();

        while (pos < len) {
            while (pos < len && (block[pos].isSpace() || block[pos] == u';')) {
                ++pos;
            }
            if (pos >= len) {
                break;
            }

            // Scan until top-level ';' or '{'
            qsizetype scan = pos;
            int parenDepth = 0;
            int bracketDepth = 0;
            QChar activeQuote;
            bool escaped = false;
            QChar terminator;

            while (scan < len) {
                const QChar ch = block[scan];
                if (escaped) {
                    escaped = false;
                    ++scan;
                    continue;
                }
                if (!activeQuote.isNull()) {
                    if (ch == u'\\') {
                        escaped = true;
                    } else if (ch == activeQuote) {
                        activeQuote = QChar();
                    }
                    ++scan;
                    continue;
                }
                if (ch == u'"' || ch == u'\'') {
                    activeQuote = ch;
                    ++scan;
                    continue;
                }
                if (ch == u'(') {
                    ++parenDepth;
                } else if (ch == u')') {
                    if (parenDepth > 0) {
                        --parenDepth;
                    }
                } else if (ch == u'[') {
                    ++bracketDepth;
                } else if (ch == u']') {
                    if (bracketDepth > 0) {
                        --bracketDepth;
                    }
                } else if ((ch == u';' || ch == u'{') && parenDepth == 0 && bracketDepth == 0) {
                    terminator = ch;
                    break;
                }
                ++scan;
            }

            const QString prelude = block.mid(pos, scan - pos).trimmed().toString();
            if (prelude.isEmpty()) {
                if (terminator == u'{') {
                    const qsizetype close = findMatchingDelimiter(block, scan, u'{', u'}');
                    pos = (close < 0) ? len : (close + 1);
                } else {
                    pos = scan + 1;
                }
                continue;
            }

            if (terminator == u'{') {
                const qsizetype closeBrace = findMatchingDelimiter(block, scan, u'{', u'}');
                if (closeBrace < 0) {
                    out.diagnostics.append(Diagnostic{
                        DiagnosticSeverity::Warning,
                        QStringLiteral("VSS_UNTERMINATED_BLOCK"),
                        QStringLiteral("Unterminated '{' block for '%1'.").arg(prelude),
                        std::nullopt,
                    });
                    break;
                }
                const QStringView innerBlock = block.mid(scan + 1, closeBrace - scan - 1);
                pos = closeBrace + 1;

                // Flush any statements seen before nested block so cascade order is preserved.
                flushStatements(parentSelectors, activeLayer, mediaConditions, supportsConditions, pendingStatements);

                if (prelude.startsWith(u'@')) {
                    const QString lowered = prelude.toLower();
                    if (lowered.startsWith(QLatin1StringView("@media"))) {
                        const QString query = prelude.mid(6).trimmed();
                        QStringList nextMedia = mediaConditions;
                        if (!query.isEmpty()) {
                            nextMedia.append(query);
                        }
                        parseBlock(
                            innerBlock,
                            currentSourceId,
                            parentSelectors,
                            activeLayer,
                            nextMedia,
                            supportsConditions,
                            importDepth,
                            nestingDepth);
                    } else if (lowered.startsWith(QLatin1StringView("@supports"))) {
                        const QString query = prelude.mid(9).trimmed();
                        QStringList nextSupports = supportsConditions;
                        if (!query.isEmpty()) {
                            nextSupports.append(query);
                        }
                        parseBlock(
                            innerBlock,
                            currentSourceId,
                            parentSelectors,
                            activeLayer,
                            mediaConditions,
                            nextSupports,
                            importDepth,
                            nestingDepth);
                    } else if (lowered.startsWith(QLatin1StringView("@layer"))) {
                        QString layerArg = prelude.mid(6).trimmed();
                        if (layerArg.isEmpty()) {
                            layerArg = QStringLiteral("__anon_layer_%1").arg(nextAnonLayer++);
                        }
                        const QString fullLayer = combineLayerName(activeLayer, layerArg);
                        registerLayer(fullLayer);
                        parseBlock(
                            innerBlock,
                            currentSourceId,
                            parentSelectors,
                            fullLayer,
                            mediaConditions,
                            supportsConditions,
                            importDepth,
                            nestingDepth);
                    } else if (lowered == QLatin1StringView("@font-face")) {
                        parseFontFaceBlock(innerBlock, mediaConditions, supportsConditions);
                    } else {
                        out.diagnostics.append(Diagnostic{
                            DiagnosticSeverity::Info,
                            QStringLiteral("VSS_UNKNOWN_AT_RULE"),
                            QStringLiteral("Ignoring unrecognized at-rule '%1'.").arg(prelude),
                            std::nullopt,
                        });
                    }
                } else {
                    const int nextNesting = parentSelectors.isEmpty() ? 0 : (nestingDepth + 1);
                    if (nextNesting > LocalVssParser::kMaxNestingDepth) {
                        out.diagnostics.append(Diagnostic{
                            DiagnosticSeverity::Warning,
                            QStringLiteral("VSS_NESTING_DEPTH_LIMIT"),
                            QStringLiteral("CSS nesting max depth (%1) exceeded at '%2'.")
                                .arg(LocalVssParser::kMaxNestingDepth)
                                .arg(prelude),
                            std::nullopt,
                        });
                        continue;
                    }
                    const QStringList selectors = expandNestedSelectors(parentSelectors, prelude);
                    parseBlock(
                        innerBlock,
                        currentSourceId,
                        selectors,
                        activeLayer,
                        mediaConditions,
                        supportsConditions,
                        importDepth,
                        nextNesting);
                }
            } else {
                // Statement terminated by ';' or end of block.
                pos = (scan < len) ? (scan + 1) : len;

                if (prelude.startsWith(u'@')) {
                    const QString lowered = prelude.toLower();
                    if (lowered.startsWith(QLatin1StringView("@import"))) {
                        handleImport(
                            QStringView(prelude).mid(7),
                            currentSourceId,
                            activeLayer,
                            mediaConditions,
                            supportsConditions,
                            importDepth);
                    } else if (lowered.startsWith(QLatin1StringView("@layer"))) {
                        const QStringList names = splitTopLevel(QStringView(prelude).mid(6), u',');
                        for (const QString& rawName : names) {
                            const QString trimmedName = rawName.trimmed();
                            if (!trimmedName.isEmpty()) {
                                registerLayer(combineLayerName(activeLayer, trimmedName));
                            }
                        }
                    } else {
                        out.diagnostics.append(Diagnostic{
                            DiagnosticSeverity::Info,
                            QStringLiteral("VSS_UNKNOWN_AT_RULE"),
                            QStringLiteral("Ignoring unrecognized at-rule statement '%1'.").arg(prelude),
                            std::nullopt,
                        });
                    }
                } else if (!parentSelectors.isEmpty()) {
                    pendingStatements.append(parseSingleStatement(prelude));
                }
            }
        }

        flushStatements(parentSelectors, activeLayer, mediaConditions, supportsConditions, pendingStatements);
    }
};

struct IndexedNode {
    const SubtreeNode* node = nullptr;
    int parentIndex = -1;
    int elementSiblingIndex = 0;
    int elementSiblingCount = 0;
    int prevElementSibling = -1;
    QVector<int> children;
};

struct IndexedTree {
    QVector<IndexedNode> nodes;

    static IndexedTree build(const SubtreeNode& root) {
        IndexedTree tree;
        tree.addNode(root, -1, 1, 1, -1);
        return tree;
    }

private:
    int addNode(
        const SubtreeNode& node,
        int parentIndex,
        int elemSiblingIdx,
        int elemSiblingCount,
        int prevElemSibling) {
        const int myIndex = static_cast<int>(nodes.size());
        IndexedNode entry;
        entry.node = &node;
        entry.parentIndex = parentIndex;
        entry.elementSiblingIndex = elemSiblingIdx;
        entry.elementSiblingCount = elemSiblingCount;
        entry.prevElementSibling = prevElemSibling;
        nodes.append(entry);

        if (parentIndex >= 0) {
            nodes[parentIndex].children.append(myIndex);
        }

        int totalElementChildren = 0;
        for (const auto& child : node.children) {
            if (child.kind == NodeKind::Element) {
                ++totalElementChildren;
            }
        }

        int currentElemOrdinal = 0;
        int lastElemChildIndex = -1;
        for (const auto& child : node.children) {
            if (child.kind == NodeKind::Element) {
                ++currentElemOrdinal;
                const int childIdx = addNode(
                    child,
                    myIndex,
                    currentElemOrdinal,
                    totalElementChildren,
                    lastElemChildIndex);
                lastElemChildIndex = childIdx;
            } else {
                addNode(child, myIndex, 0, 0, -1);
            }
        }

        return myIndex;
    }
};

bool isBooleanAttrTrue(const SubtreeNode& node, QStringView attrName) {
    const auto val = node.attribute(attrName);
    if (!val.has_value()) {
        return false;
    }
    const QString lowered = val->trimmed().toLower();
    return lowered.isEmpty()
        || lowered == QLatin1StringView("true")
        || lowered == attrName.toString().toLower()
        || lowered == QLatin1StringView("1");
}

bool matchesAttr(const SubtreeNode& node, const VssAttrMatcher& matcher) {
    const auto attrVal = node.attribute(matcher.name);
    if (!attrVal.has_value()) {
        return false;
    }
    switch (matcher.op) {
    case VssAttrMatcher::Op::Exists:
        return true;
    case VssAttrMatcher::Op::Equals:
        return *attrVal == matcher.value;
    case VssAttrMatcher::Op::Prefix:
        return !matcher.value.isEmpty() && attrVal->startsWith(matcher.value, Qt::CaseSensitive);
    case VssAttrMatcher::Op::Suffix:
        return !matcher.value.isEmpty() && attrVal->endsWith(matcher.value, Qt::CaseSensitive);
    case VssAttrMatcher::Op::Substring:
        return !matcher.value.isEmpty() && attrVal->contains(matcher.value, Qt::CaseSensitive);
    case VssAttrMatcher::Op::Word: {
        if (matcher.value.isEmpty()) {
            return false;
        }
        static const QRegularExpression kWs(QStringLiteral("\\s+"));
        return attrVal->trimmed().split(kWs, Qt::SkipEmptyParts)
            .contains(matcher.value, Qt::CaseSensitive);
    }
    case VssAttrMatcher::Op::DashPrefix:
        return *attrVal == matcher.value || attrVal->startsWith(matcher.value + u'-', Qt::CaseSensitive);
    }
    return false;
}

bool matchesPseudo(
    const IndexedTree& tree,
    int nodeIndex,
    const VssPseudoClass& pc,
    const VssEvalState& state) {
    const IndexedNode& entry = tree.nodes[nodeIndex];
    const SubtreeNode& node = *entry.node;

    switch (pc.kind) {
    case VssPseudoClass::Kind::Root:
        return entry.parentIndex < 0;
    case VssPseudoClass::Kind::Focus:
        return (state.focusedNodeId.has_value() && *state.focusedNodeId == node.id)
            || isBooleanAttrTrue(node, u"focused")
            || isBooleanAttrTrue(node, u"data-focus");
    case VssPseudoClass::Kind::Hover:
        return state.hoveredNodeIds.contains(node.id)
            || isBooleanAttrTrue(node, u"hovered")
            || isBooleanAttrTrue(node, u"data-hover");
    case VssPseudoClass::Kind::Active:
        return state.activeNodeIds.contains(node.id)
            || isBooleanAttrTrue(node, u"active")
            || isBooleanAttrTrue(node, u"data-active");
    case VssPseudoClass::Kind::Disabled: {
        if (isBooleanAttrTrue(node, u"disabled")) {
            return true;
        }
        const auto enabled = node.attribute(u"enabled");
        return enabled.has_value() && enabled->trimmed().toLower() == QLatin1StringView("false");
    }
    case VssPseudoClass::Kind::Checked:
        return isBooleanAttrTrue(node, u"checked");
    case VssPseudoClass::Kind::FirstChild:
        return entry.elementSiblingIndex == 1;
    case VssPseudoClass::Kind::LastChild:
        return entry.elementSiblingIndex > 0 && entry.elementSiblingIndex == entry.elementSiblingCount;
    case VssPseudoClass::Kind::NthChild:
        return entry.elementSiblingIndex > 0 && pc.nth.matches(entry.elementSiblingIndex);
    }
    return false;
}

bool matchesCompound(
    const IndexedTree& tree,
    int nodeIndex,
    const VssCompoundSelector& compound,
    const VssEvalState& state) {
    const SubtreeNode& node = *tree.nodes[nodeIndex].node;
    if (node.kind != NodeKind::Element) {
        return false;
    }

    if (!compound.universal && !compound.tag.isEmpty()) {
        if (node.tag != compound.tag) {
            return false;
        }
    }

    if (!compound.ids.isEmpty()) {
        const auto idAttr = node.attribute(u"id");
        if (!idAttr.has_value()) {
            return false;
        }
        for (const QString& reqId : compound.ids) {
            if (*idAttr != reqId) {
                return false;
            }
        }
    }

    if (!compound.classes.isEmpty()) {
        const QStringList classes = node.classList();
        for (const QString& reqCls : compound.classes) {
            if (!classes.contains(reqCls, Qt::CaseSensitive)) {
                return false;
            }
        }
    }

    for (const auto& attr : compound.attributes) {
        if (!matchesAttr(node, attr)) {
            return false;
        }
    }

    for (const auto& pc : compound.pseudoClasses) {
        if (!matchesPseudo(tree, nodeIndex, pc, state)) {
            return false;
        }
    }

    return true;
}

bool matchesComplexAt(
    const IndexedTree& tree,
    int nodeIndex,
    const VssComplexSelector& selector,
    qsizetype compoundIdx,
    const VssEvalState& state) {
    if (nodeIndex < 0 || !matchesCompound(tree, nodeIndex, selector.compounds[compoundIdx], state)) {
        return false;
    }
    if (compoundIdx == 0) {
        return true;
    }

    const VssCombinator comb = selector.combinators[compoundIdx - 1];
    switch (comb) {
    case VssCombinator::Child:
        return matchesComplexAt(tree, tree.nodes[nodeIndex].parentIndex, selector, compoundIdx - 1, state);
    case VssCombinator::Descendant: {
        int ancestor = tree.nodes[nodeIndex].parentIndex;
        while (ancestor >= 0) {
            if (matchesComplexAt(tree, ancestor, selector, compoundIdx - 1, state)) {
                return true;
            }
            ancestor = tree.nodes[ancestor].parentIndex;
        }
        return false;
    }
    case VssCombinator::NextSibling:
        return matchesComplexAt(tree, tree.nodes[nodeIndex].prevElementSibling, selector, compoundIdx - 1, state);
    case VssCombinator::SubsequentSibling: {
        int prev = tree.nodes[nodeIndex].prevElementSibling;
        while (prev >= 0) {
            if (matchesComplexAt(tree, prev, selector, compoundIdx - 1, state)) {
                return true;
            }
            prev = tree.nodes[prev].prevElementSibling;
        }
        return false;
    }
    }
    return false;
}

bool matchesComplexSelector(
    const IndexedTree& tree,
    int nodeIndex,
    const VssComplexSelector& selector,
    const VssEvalState& state) {
    if (selector.compounds.isEmpty()) {
        return false;
    }
    return matchesComplexAt(tree, nodeIndex, selector, selector.compounds.size() - 1, state);
}

struct ExpansionContext {
    const QMap<QString, QString>& customProps;
    const QMap<QString, QString>& nodeAttrs;
    NodeId nodeId = kInvalidNodeId;
    QVector<Diagnostic>& diagnostics;
    QSet<QString> activeVars;
    qsizetype bytesRemaining = LocalVssEngine::kMaxVarExpansionBytes;
    int stepsRemaining = LocalVssEngine::kMaxVarExpansionSteps;
    bool limitHit = false;
    bool depthDiagnosticEmitted = false;
    bool sizeDiagnosticEmitted = false;
};

QString expandValueFunctions(
    QStringView input,
    ExpansionContext& ctx,
    int depth,
    bool& cycleDetected) {
    if (ctx.limitHit) {
        return {};
    }
    if (depth > LocalVssEngine::kMaxVarExpansionDepth) {
        ctx.limitHit = true;
        if (!ctx.depthDiagnosticEmitted) {
            ctx.depthDiagnosticEmitted = true;
            ctx.diagnostics.append(Diagnostic{
                DiagnosticSeverity::Warning,
                QStringLiteral("VSS_VAR_DEPTH_LIMIT"),
                QStringLiteral("var()/attr() expansion depth limit (%1) exceeded.")
                    .arg(LocalVssEngine::kMaxVarExpansionDepth),
                ctx.nodeId,
            });
        }
        return {};
    }

    QString out;
    out.reserve(std::min<qsizetype>(input.size(), ctx.bytesRemaining));

    auto appendBounded = [&](QStringView chunk) -> bool {
        if (chunk.size() > ctx.bytesRemaining) {
            out.append(chunk.left(ctx.bytesRemaining));
            ctx.bytesRemaining = 0;
            ctx.limitHit = true;
            if (!ctx.sizeDiagnosticEmitted) {
                ctx.sizeDiagnosticEmitted = true;
                ctx.diagnostics.append(Diagnostic{
                    DiagnosticSeverity::Warning,
                    QStringLiteral("VSS_VAR_SIZE_LIMIT"),
                    QStringLiteral("var()/attr() expansion byte cap (%1) exceeded.")
                        .arg(LocalVssEngine::kMaxVarExpansionBytes),
                    ctx.nodeId,
                });
            }
            return false;
        }
        out.append(chunk);
        ctx.bytesRemaining -= chunk.size();
        return true;
    };

    qsizetype i = 0;
    const qsizetype len = input.size();
    while (i < len && !ctx.limitHit) {
        // Check for var( or attr( NOT preceded by an identifier character.
        const bool boundary = (i == 0 || !isIdentChar(input[i - 1]));
        const bool isVar = boundary && (i + 4 <= len)
            && input.mid(i, 4).compare(QLatin1StringView("var("), Qt::CaseInsensitive) == 0;
        const bool isAttr = !isVar && boundary && (i + 5 <= len)
            && input.mid(i, 5).compare(QLatin1StringView("attr("), Qt::CaseInsensitive) == 0;

        if (!isVar && !isAttr) {
            if (!appendBounded(input.mid(i, 1))) {
                break;
            }
            ++i;
            continue;
        }

        const qsizetype openParen = isVar ? (i + 3) : (i + 4);
        const qsizetype closeParen = findMatchingDelimiter(input, openParen, u'(', u')');
        if (closeParen < 0) {
            if (!appendBounded(input.mid(i))) {
                break;
            }
            break;
        }

        if (ctx.stepsRemaining <= 0) {
            ctx.limitHit = true;
            if (!ctx.sizeDiagnosticEmitted) {
                ctx.sizeDiagnosticEmitted = true;
                ctx.diagnostics.append(Diagnostic{
                    DiagnosticSeverity::Warning,
                    QStringLiteral("VSS_VAR_SIZE_LIMIT"),
                    QStringLiteral("var()/attr() expansion step limit (%1) exceeded.")
                        .arg(LocalVssEngine::kMaxVarExpansionSteps),
                    ctx.nodeId,
                });
            }
            break;
        }
        --ctx.stepsRemaining;

        const QStringView argsView = input.mid(openParen + 1, closeParen - openParen - 1);
        const qsizetype comma = findTopLevelChar(argsView, u',');
        const QString firstArg = (comma < 0 ? argsView : argsView.left(comma)).trimmed().toString();
        const std::optional<QStringView> fallback = (comma < 0)
            ? std::nullopt
            : std::optional<QStringView>(argsView.mid(comma + 1).trimmed());

        if (isVar) {
            if (ctx.activeVars.contains(firstArg)) {
                ctx.diagnostics.append(Diagnostic{
                    DiagnosticSeverity::Warning,
                    QStringLiteral("VSS_VAR_CYCLE"),
                    QStringLiteral("Cyclic custom property reference detected for '%1'.").arg(firstArg),
                    ctx.nodeId,
                });
                if (fallback.has_value()) {
                    bool fbCycle = false;
                    const QString expandedFallback = expandValueFunctions(*fallback, ctx, depth + 1, fbCycle);
                    if (fbCycle) {
                        cycleDetected = true;
                    }
                    if (!appendBounded(expandedFallback)) {
                        break;
                    }
                } else {
                    cycleDetected = true;
                }
            } else if (const auto it = ctx.customProps.find(firstArg); it != ctx.customProps.end()) {
                ctx.activeVars.insert(firstArg);
                bool innerCycle = false;
                const QString expandedVal = expandValueFunctions(it.value(), ctx, depth + 1, innerCycle);
                ctx.activeVars.remove(firstArg);
                if (innerCycle) {
                    if (fallback.has_value()) {
                        bool fbCycle = false;
                        const QString expandedFallback = expandValueFunctions(*fallback, ctx, depth + 1, fbCycle);
                        if (fbCycle) {
                            cycleDetected = true;
                        }
                        if (!appendBounded(expandedFallback)) {
                            break;
                        }
                    } else {
                        cycleDetected = true;
                    }
                } else if (!appendBounded(expandedVal)) {
                    break;
                }
            } else if (fallback.has_value()) {
                bool fbCycle = false;
                const QString expandedFallback = expandValueFunctions(*fallback, ctx, depth + 1, fbCycle);
                if (fbCycle) {
                    cycleDetected = true;
                }
                if (!appendBounded(expandedFallback)) {
                    break;
                }
            }
        } else {
            // attr(name[, fallback])
            if (const auto it = ctx.nodeAttrs.find(firstArg); it != ctx.nodeAttrs.end()) {
                if (!appendBounded(it.value())) {
                    break;
                }
            } else if (fallback.has_value()) {
                bool fbCycle = false;
                const QString expandedFallback = expandValueFunctions(*fallback, ctx, depth + 1, fbCycle);
                if (fbCycle) {
                    cycleDetected = true;
                }
                if (!appendBounded(expandedFallback)) {
                    break;
                }
            }
        }

        i = closeParen + 1;
    }

    return out;
}

} // namespace

StylesheetContentTypeStatus classifyStylesheetContentType(QStringView contentType, QStringView dialect) {
    QString base = contentType.toString();
    const qsizetype semi = base.indexOf(u';');
    if (semi >= 0) {
        base = base.left(semi);
    }
    base = base.trimmed().toLower();
    if (base.isEmpty()) {
        return StylesheetContentTypeStatus::Accepted;
    }
    if (base == kGenericVssMediaType) {
        return StylesheetContentTypeStatus::Accepted;
    }

    const QString loweredDialect = dialect.trimmed().toString().toLower();
    const QString expectedText = QStringLiteral("text/%1+vss").arg(loweredDialect);
    const QString expectedLegacy = QStringLiteral("application/%1+vss").arg(loweredDialect);
    if (base == expectedText || base == expectedLegacy) {
        return StylesheetContentTypeStatus::Accepted;
    }

    if ((base.startsWith(QLatin1StringView("text/")) || base.startsWith(QLatin1StringView("application/")))
        && base.endsWith(QLatin1StringView("+vss"))) {
        return StylesheetContentTypeStatus::DialectMismatch;
    }

    return StylesheetContentTypeStatus::Unsupported;
}

bool isSafeVssUrl(QStringView url) {
    QString cleaned;
    cleaned.reserve(url.size());
    for (QChar ch : url) {
        const ushort u = ch.unicode();
        if (u <= 0x20 || u == 0x7F) {
            continue;
        }
        cleaned.append(ch.toLower());
    }
    if (cleaned.isEmpty()) {
        return false;
    }

    const qsizetype colon = cleaned.indexOf(u':');
    if (colon > 0) {
        bool validScheme = cleaned[0].isLetter();
        for (qsizetype i = 1; i < colon && validScheme; ++i) {
            const QChar ch = cleaned[i];
            validScheme = ch.isLetterOrNumber() || ch == u'+' || ch == u'-' || ch == u'.';
        }
        if (validScheme) {
            const QString scheme = cleaned.left(colon);
            if (scheme == QLatin1StringView("javascript")
                || scheme == QLatin1StringView("vbscript")
                || scheme == QLatin1StringView("file")) {
                return false;
            }
        }
    }
    return true;
}

DialectCapabilities::DialectCapabilities(QString dialect)
    : m_dialect(std::move(dialect)) {}

DialectCapabilities DialectCapabilities::qtDefault() {
    DialectCapabilities caps{QString(kDialectName)};

    const QStringList modifiers = {
        QStringLiteral("padding"),
        QStringLiteral("margin"),
        QStringLiteral("spacing"),
        QStringLiteral("background"),
        QStringLiteral("foreground"),
        QStringLiteral("color"),
        QStringLiteral("corner-radius"),
        QStringLiteral("cornerRadius"),
        QStringLiteral("border"),
        QStringLiteral("border-width"),
        QStringLiteral("border-color"),
        QStringLiteral("shadow"),
        QStringLiteral("elevation"),
        QStringLiteral("opacity"),
        QStringLiteral("font"),
        QStringLiteral("font-family"),
        QStringLiteral("font-size"),
        QStringLiteral("font-weight"),
        QStringLiteral("width"),
        QStringLiteral("height"),
        QStringLiteral("min-width"),
        QStringLiteral("max-width"),
        QStringLiteral("min-height"),
        QStringLiteral("max-height"),
        QStringLiteral("frame"),
        QStringLiteral("alignment"),
        QStringLiteral("fill-width"),
        QStringLiteral("fill-height"),
        QStringLiteral("blur"),
        QStringLiteral("backdrop-blur"),
        QStringLiteral("hyprland-blur"),
        QStringLiteral("cursor"),
        QStringLiteral("transition"),
        QStringLiteral("animation"),
        QStringLiteral("clip"),
        QStringLiteral("scale"),
        QStringLiteral("offset"),
        QStringLiteral("z-index"),
    };
    for (const QString& m : modifiers) {
        caps.registerModifier(m);
        caps.registerProperty(m);
    }

    const QStringList features = {
        QStringLiteral("qt-quick"),
        QStringLiteral("qt-controls2"),
        QStringLiteral("wayland-layer-shell"),
        QStringLiteral("hyprland-blur"),
        QStringLiteral("nesting"),
        QStringLiteral("layers"),
        QStringLiteral("custom-properties"),
        QStringLiteral("font-face"),
    };
    for (const QString& f : features) {
        caps.registerFeature(f);
    }

    const QStringList pseudos = {
        QStringLiteral("root"),
        QStringLiteral("focus"),
        QStringLiteral("hover"),
        QStringLiteral("active"),
        QStringLiteral("disabled"),
        QStringLiteral("checked"),
        QStringLiteral("first-child"),
        QStringLiteral("last-child"),
        QStringLiteral("nth-child"),
    };
    for (const QString& p : pseudos) {
        caps.registerPseudoClass(p);
    }

    caps.clearCache();
    return caps;
}

void DialectCapabilities::registerModifier(const QString& name) {
    m_modifiers.insert(name.trimmed().toLower());
    clearCache();
}

void DialectCapabilities::registerProperty(const QString& name) {
    m_properties.insert(name.trimmed().toLower());
    clearCache();
}

void DialectCapabilities::registerFeature(const QString& name) {
    m_features.insert(name.trimmed().toLower());
    clearCache();
}

void DialectCapabilities::registerPseudoClass(const QString& name) {
    m_pseudoClasses.insert(name.trimmed().toLower());
    clearCache();
}

bool DialectCapabilities::hasModifier(QStringView name) const {
    return m_modifiers.contains(name.trimmed().toString().toLower());
}

bool DialectCapabilities::hasProperty(QStringView name) const {
    return m_properties.contains(name.trimmed().toString().toLower());
}

bool DialectCapabilities::hasFeature(QStringView name) const {
    return m_features.contains(name.trimmed().toString().toLower());
}

bool DialectCapabilities::hasPseudoClass(QStringView name) const {
    return m_pseudoClasses.contains(name.trimmed().toString().toLower());
}

bool DialectCapabilities::evaluateSupports(QStringView query) const {
    const QString key = query.trimmed().toString();
    if (const auto it = m_supportsCache.constFind(key); it != m_supportsCache.cend()) {
        ++m_cacheHits;
        return it.value();
    }
    ++m_cacheMisses;
    const bool result = evaluateSupportsUncached(key);
    m_supportsCache.insert(key, result);
    return result;
}

void DialectCapabilities::clearCache() const {
    m_supportsCache.clear();
    m_cacheHits = 0;
    m_cacheMisses = 0;
}

bool DialectCapabilities::evaluateSupportsUncached(QStringView query) const {
    SupportsExprParser parser(query, *this);
    return parser.parse();
}

VssStatement VssStatement::modifier(QString statement) {
    VssStatement stmt;
    stmt.kind = Kind::Modifier;
    stmt.raw = std::move(statement);
    return stmt;
}

VssStatement VssStatement::customProperty(QString name, QString value) {
    VssStatement stmt;
    stmt.kind = Kind::CustomProperty;
    stmt.propertyName = std::move(name);
    stmt.propertyValue = std::move(value);
    return stmt;
}

VssStatement VssStatement::reset() {
    VssStatement stmt;
    stmt.kind = Kind::Reset;
    stmt.raw = QStringLiteral("reset");
    return stmt;
}

bool VssNthFormula::matches(int oneBasedIndex) const {
    if (oneBasedIndex <= 0) {
        return false;
    }
    if (a == 0) {
        return oneBasedIndex == b;
    }
    const int diff = oneBasedIndex - b;
    if (diff % a != 0) {
        return false;
    }
    return (diff / a) >= 0;
}

QString LocalVssParser::stripCommentsAndBom(QStringView source) {
    qsizetype start = 0;
    if (!source.isEmpty() && source.front() == QChar(0xFEFF)) {
        start = 1;
    }

    QString out;
    out.reserve(source.size() - start);

    QChar activeQuote;
    bool escaped = false;
    qsizetype i = start;
    const qsizetype len = source.size();

    while (i < len) {
        const QChar ch = source[i];
        if (escaped) {
            out.append(ch);
            escaped = false;
            ++i;
            continue;
        }
        if (!activeQuote.isNull()) {
            out.append(ch);
            if (ch == u'\\') {
                escaped = true;
            } else if (ch == activeQuote) {
                activeQuote = QChar();
            }
            ++i;
            continue;
        }
        if (ch == u'"' || ch == u'\'') {
            activeQuote = ch;
            out.append(ch);
            ++i;
            continue;
        }
        if (ch == u'/' && i + 1 < len && source[i + 1] == u'*') {
            qsizetype end = i + 2;
            while (end + 1 < len && !(source[end] == u'*' && source[end + 1] == u'/')) {
                ++end;
            }
            const qsizetype afterComment = (end + 1 < len) ? (end + 2) : len;
            // Preserve token separation when both surrounding chars are identifier/number chars.
            if (!out.isEmpty() && afterComment < len
                && isIdentChar(out.back()) && isIdentChar(source[afterComment])) {
                out.append(u' ');
            }
            i = afterComment;
            continue;
        }

        out.append(ch);
        ++i;
    }

    return out;
}

std::optional<VssComplexSelector> LocalVssParser::parseSelector(QStringView selectorText) {
    const QString trimmed = selectorText.trimmed().toString();
    if (trimmed.isEmpty()) {
        return std::nullopt;
    }

    VssComplexSelector complex;
    complex.rawText = trimmed;

    qsizetype pos = 0;
    const qsizetype len = trimmed.size();

    auto parseCompound = [&]() -> std::optional<VssCompoundSelector> {
        VssCompoundSelector comp;
        bool parsedAny = false;

        if (pos < len && trimmed[pos] == u'*') {
            comp.universal = true;
            parsedAny = true;
            ++pos;
        } else if (pos < len && (trimmed[pos].isLetter() || trimmed[pos] == u'_')) {
            const qsizetype start = pos;
            while (pos < len && isIdentChar(trimmed[pos])) {
                ++pos;
            }
            comp.tag = trimmed.mid(start, pos - start);
            ++complex.specificity.types;
            parsedAny = true;
        }

        while (pos < len) {
            const QChar ch = trimmed[pos];
            if (ch == u'#') {
                ++pos;
                const qsizetype start = pos;
                while (pos < len && isIdentChar(trimmed[pos])) {
                    ++pos;
                }
                if (pos == start) {
                    return std::nullopt;
                }
                comp.ids.append(trimmed.mid(start, pos - start));
                ++complex.specificity.ids;
                parsedAny = true;
            } else if (ch == u'.') {
                ++pos;
                const qsizetype start = pos;
                while (pos < len && isIdentChar(trimmed[pos])) {
                    ++pos;
                }
                if (pos == start) {
                    return std::nullopt;
                }
                comp.classes.append(trimmed.mid(start, pos - start));
                ++complex.specificity.classes;
                parsedAny = true;
            } else if (ch == u'[') {
                const qsizetype close = findMatchingDelimiter(trimmed, pos, u'[', u']');
                if (close < 0) {
                    return std::nullopt;
                }
                const QString inner = trimmed.mid(pos + 1, close - pos - 1).trimmed();
                pos = close + 1;
                if (inner.isEmpty()) {
                    return std::nullopt;
                }

                VssAttrMatcher matcher;
                const qsizetype eqPos = inner.indexOf(u'=');
                if (eqPos < 0) {
                    matcher.name = inner;
                    matcher.op = VssAttrMatcher::Op::Exists;
                } else {
                    QString left = inner.left(eqPos);
                    const QString right = inner.mid(eqPos + 1).trimmed();
                    matcher.op = VssAttrMatcher::Op::Equals;
                    if (left.endsWith(u'^')) {
                        matcher.op = VssAttrMatcher::Op::Prefix;
                        left.chop(1);
                    } else if (left.endsWith(u'$')) {
                        matcher.op = VssAttrMatcher::Op::Suffix;
                        left.chop(1);
                    } else if (left.endsWith(u'*')) {
                        matcher.op = VssAttrMatcher::Op::Substring;
                        left.chop(1);
                    } else if (left.endsWith(u'~')) {
                        matcher.op = VssAttrMatcher::Op::Word;
                        left.chop(1);
                    } else if (left.endsWith(u'|')) {
                        matcher.op = VssAttrMatcher::Op::DashPrefix;
                        left.chop(1);
                    }
                    matcher.name = left.trimmed();
                    matcher.value = unquoteString(right);
                }
                if (matcher.name.isEmpty()) {
                    return std::nullopt;
                }
                comp.attributes.append(std::move(matcher));
                ++complex.specificity.classes;
                parsedAny = true;
            } else if (ch == u':') {
                ++pos;
                if (pos < len && trimmed[pos] == u':') {
                    // Pseudo-elements are not supported in VSS 1.0 Core selectors.
                    return std::nullopt;
                }
                const qsizetype start = pos;
                while (pos < len && isIdentChar(trimmed[pos])) {
                    ++pos;
                }
                if (pos == start) {
                    return std::nullopt;
                }
                const QString name = trimmed.mid(start, pos - start).toLower();
                VssPseudoClass pc;
                if (name == QLatin1StringView("root")) {
                    pc.kind = VssPseudoClass::Kind::Root;
                } else if (name == QLatin1StringView("focus")) {
                    pc.kind = VssPseudoClass::Kind::Focus;
                } else if (name == QLatin1StringView("hover")) {
                    pc.kind = VssPseudoClass::Kind::Hover;
                } else if (name == QLatin1StringView("active")) {
                    pc.kind = VssPseudoClass::Kind::Active;
                } else if (name == QLatin1StringView("disabled")) {
                    pc.kind = VssPseudoClass::Kind::Disabled;
                } else if (name == QLatin1StringView("checked")) {
                    pc.kind = VssPseudoClass::Kind::Checked;
                } else if (name == QLatin1StringView("first-child")) {
                    pc.kind = VssPseudoClass::Kind::FirstChild;
                } else if (name == QLatin1StringView("last-child")) {
                    pc.kind = VssPseudoClass::Kind::LastChild;
                } else if (name == QLatin1StringView("nth-child")) {
                    if (pos >= len || trimmed[pos] != u'(') {
                        return std::nullopt;
                    }
                    const qsizetype close = findMatchingDelimiter(trimmed, pos, u'(', u')');
                    if (close < 0) {
                        return std::nullopt;
                    }
                    const auto formula = parseNthFormula(QStringView(trimmed).mid(pos + 1, close - pos - 1));
                    if (!formula.has_value()) {
                        return std::nullopt;
                    }
                    pc.kind = VssPseudoClass::Kind::NthChild;
                    pc.nth = *formula;
                    pos = close + 1;
                } else {
                    return std::nullopt;
                }
                comp.pseudoClasses.append(pc);
                ++complex.specificity.classes;
                parsedAny = true;
            } else {
                break;
            }
        }

        if (!parsedAny) {
            return std::nullopt;
        }
        return comp;
    };

    auto first = parseCompound();
    if (!first.has_value()) {
        return std::nullopt;
    }
    complex.compounds.append(std::move(*first));

    while (pos < len) {
        bool sawSpace = false;
        while (pos < len && trimmed[pos].isSpace()) {
            sawSpace = true;
            ++pos;
        }
        if (pos >= len) {
            break;
        }

        VssCombinator comb = VssCombinator::Descendant;
        if (trimmed[pos] == u'>') {
            comb = VssCombinator::Child;
            ++pos;
        } else if (trimmed[pos] == u'+') {
            comb = VssCombinator::NextSibling;
            ++pos;
        } else if (trimmed[pos] == u'~') {
            comb = VssCombinator::SubsequentSibling;
            ++pos;
        } else if (!sawSpace) {
            return std::nullopt;
        }

        while (pos < len && trimmed[pos].isSpace()) {
            ++pos;
        }
        if (pos >= len) {
            return std::nullopt;
        }

        auto next = parseCompound();
        if (!next.has_value()) {
            return std::nullopt;
        }
        complex.combinators.append(comb);
        complex.compounds.append(std::move(*next));
    }

    return complex;
}

QVector<VssStatement> LocalVssParser::parseInlineStyle(QStringView inlineStyle) {
    QVector<VssStatement> result;
    const QString cleaned = stripCommentsAndBom(inlineStyle).trimmed();
    if (cleaned.isEmpty()) {
        return result;
    }

    const QStringList semiParts = splitTopLevel(cleaned, u';');
    for (const QString& rawPart : semiParts) {
        const QString part = rawPart.trimmed();
        if (part.isEmpty()) {
            continue;
        }

        // Dot-chain syntax: .padding(12).background("#1a1b26").opacity(0.85)
        if (part.size() >= 2 && part[0] == u'.' && isIdentStart(part[1])) {
            int parenDepth = 0;
            int bracketDepth = 0;
            QChar activeQuote;
            bool escaped = false;
            QString current;

            for (qsizetype i = 0; i < part.size(); ++i) {
                const QChar ch = part[i];
                if (escaped) {
                    current.append(ch);
                    escaped = false;
                    continue;
                }
                if (!activeQuote.isNull()) {
                    current.append(ch);
                    if (ch == u'\\') {
                        escaped = true;
                    } else if (ch == activeQuote) {
                        activeQuote = QChar();
                    }
                    continue;
                }
                if (ch == u'"' || ch == u'\'') {
                    activeQuote = ch;
                    current.append(ch);
                } else if (ch == u'(') {
                    ++parenDepth;
                    current.append(ch);
                } else if (ch == u')') {
                    if (parenDepth > 0) {
                        --parenDepth;
                    }
                    current.append(ch);
                } else if (ch == u'[') {
                    ++bracketDepth;
                    current.append(ch);
                } else if (ch == u']') {
                    if (bracketDepth > 0) {
                        --bracketDepth;
                    }
                    current.append(ch);
                } else if (ch == u'.' && parenDepth == 0 && bracketDepth == 0
                           && i + 1 < part.size() && isIdentStart(part[i + 1])) {
                    const QString trimmedCall = current.trimmed();
                    if (!trimmedCall.isEmpty()) {
                        result.append(parseSingleStatement(trimmedCall));
                    }
                    current.clear();
                } else {
                    current.append(ch);
                }
            }
            const QString trimmedTail = current.trimmed();
            if (!trimmedTail.isEmpty()) {
                result.append(parseSingleStatement(trimmedTail));
            }
        } else {
            result.append(parseSingleStatement(part));
        }
    }

    return result;
}

bool LocalVssParser::evaluateMediaQuery(QStringView query, const ClientProfile& profile) {
    const QString trimmed = query.trimmed().toString();
    if (trimmed.isEmpty()) {
        return true;
    }

    const QStringList list = splitTopLevel(trimmed, u',');
    for (const QString& item : list) {
        const QString single = item.trimmed();
        if (single.isEmpty()) {
            continue;
        }
        MediaExprParser parser(single, profile);
        if (parser.parse()) {
            return true;
        }
    }
    return false;
}

ParsedVssStylesheet LocalVssParser::parse(
    QStringView source,
    const QString& sourceId,
    const StylesheetFetcher& fetcher,
    const QString& dialect) {
    VssStylesheetInput input;
    input.sourceId = sourceId;
    input.contentType = QString(kVssMediaType);
    input.content = source.toString();
    return parseMultiple({input}, fetcher, dialect);
}

ParsedVssStylesheet LocalVssParser::parseMultiple(
    const QVector<VssStylesheetInput>& inputs,
    const StylesheetFetcher& fetcher,
    const QString& dialect) {
    ParserState state;
    state.fetcher = fetcher;
    state.dialect = dialect.isEmpty() ? QString(kDialectName) : dialect;

    for (const auto& input : inputs) {
        const auto ctStatus = classifyStylesheetContentType(input.contentType, state.dialect);
        if (ctStatus == StylesheetContentTypeStatus::DialectMismatch) {
            state.out.diagnostics.append(Diagnostic{
                DiagnosticSeverity::Info,
                QStringLiteral("VSS_DIALECT_MISMATCH"),
                QStringLiteral("Skipping stylesheet '%1' with mismatched Content-Type '%2'.")
                    .arg(input.sourceId.isEmpty() ? QStringLiteral("<inline>") : input.sourceId,
                         input.contentType),
                std::nullopt,
            });
            continue;
        }
        if (ctStatus == StylesheetContentTypeStatus::Unsupported) {
            state.out.diagnostics.append(Diagnostic{
                DiagnosticSeverity::Warning,
                QStringLiteral("VSS_UNSUPPORTED_CONTENT_TYPE"),
                QStringLiteral("Skipping stylesheet '%1' with unsupported Content-Type '%2'.")
                    .arg(input.sourceId.isEmpty() ? QStringLiteral("<inline>") : input.sourceId,
                         input.contentType),
                std::nullopt,
            });
            continue;
        }

        if (!input.sourceId.isEmpty()) {
            state.activeImports.insert(input.sourceId);
        }
        QStringList initialMedia;
        if (!input.media.trimmed().isEmpty()) {
            initialMedia.append(input.media.trimmed());
        }
        const QString stripped = stripCommentsAndBom(input.content);
        state.parseBlock(
            stripped,
            input.sourceId,
            {},
            {},
            initialMedia,
            {},
            0,
            0);
        if (!input.sourceId.isEmpty()) {
            state.activeImports.remove(input.sourceId);
        }
    }

    return std::move(state.out);
}

LocalVssEngine::LocalVssEngine(DialectCapabilities capabilities)
    : m_capabilities(std::move(capabilities)) {}

VssEngineResult LocalVssEngine::evaluate(
    const SubtreeNode& root,
    const ParsedVssStylesheet& stylesheet,
    const ClientProfile& profile,
    const VssEvalState& state,
    const QHash<NodeId, QStringList>* previousModifiers) const {
    VssEngineResult result;
    result.diagnostics.append(stylesheet.diagnostics);

    // Precompute layer rank table (earlier declared layer = lower priority, unlayered = INT_MAX).
    QHash<QString, int> layerRankMap;
    for (int i = 0; i < static_cast<int>(stylesheet.layerOrder.size()); ++i) {
        layerRankMap.insert(stylesheet.layerOrder[i], i);
    }
    const auto rankOfLayer = [&](const QString& layerName) -> int {
        if (layerName.isEmpty()) {
            return std::numeric_limits<int>::max();
        }
        const auto it = layerRankMap.constFind(layerName);
        if (it != layerRankMap.cend()) {
            return it.value();
        }
        return static_cast<int>(stylesheet.layerOrder.size());
    };

    const auto conditionsMatch = [&](const QStringList& mediaConds, const QStringList& supportsConds) -> bool {
        for (const QString& mq : mediaConds) {
            if (!LocalVssParser::evaluateMediaQuery(mq, profile)) {
                return false;
            }
        }
        for (const QString& sq : supportsConds) {
            if (!m_capabilities.evaluateSupports(sq)) {
                return false;
            }
        }
        return true;
    };

    // Filter active @font-face declarations.
    for (const auto& ff : stylesheet.fontFaces) {
        if (conditionsMatch(ff.mediaConditions, ff.supportsConditions)) {
            result.activeFontFaces.append(ff.descriptor);
        }
    }

    // Filter active rules once per evaluation pass.
    QVector<const VssRule*> activeRules;
    activeRules.reserve(stylesheet.rules.size());
    for (const auto& rule : stylesheet.rules) {
        if (conditionsMatch(rule.mediaConditions, rule.supportsConditions)) {
            activeRules.append(&rule);
        }
    }

    const IndexedTree tree = IndexedTree::build(root);

    struct MatchedRule {
        int layerRank = 0;
        VssSpecificity specificity;
        int sourceOrder = 0;
        const VssRule* rule = nullptr;
    };

    // Nodes in IndexedTree are stored in pre-order (parent always precedes children),
    // so iterating linearly from 0..N-1 naturally propagates inherited custom properties!
    for (int idx = 0; idx < static_cast<int>(tree.nodes.size()); ++idx) {
        const IndexedNode& entry = tree.nodes[idx];
        const SubtreeNode& node = *entry.node;

        QMap<QString, QString> customProps;
        if (entry.parentIndex >= 0) {
            const NodeId parentId = tree.nodes[entry.parentIndex].node->id;
            if (const auto parentIt = result.customPropertiesByNode.constFind(parentId);
                parentIt != result.customPropertiesByNode.cend()) {
                customProps = parentIt.value();
            }
        }

        if (node.kind != NodeKind::Element) {
            result.customPropertiesByNode.insert(node.id, std::move(customProps));
            continue;
        }

        QVector<MatchedRule> matched;
        for (const VssRule* rule : activeRules) {
            if (matchesComplexSelector(tree, idx, rule->selector, state)) {
                matched.append(MatchedRule{
                    rankOfLayer(rule->layerName),
                    rule->selector.specificity,
                    rule->sourceOrder,
                    rule,
                });
            }
        }

        std::stable_sort(matched.begin(), matched.end(), [](const MatchedRule& a, const MatchedRule& b) {
            if (a.layerRank != b.layerRank) {
                return a.layerRank < b.layerRank;
            }
            if (a.specificity != b.specificity) {
                return a.specificity < b.specificity;
            }
            return a.sourceOrder < b.sourceOrder;
        });

        // Parse inline style="..." statements (highest-precedence cascade layer).
        QVector<VssStatement> inlineStatements;
        if (const auto inlineAttr = node.attribute(u"style"); inlineAttr.has_value()) {
            inlineStatements = LocalVssParser::parseInlineStyle(*inlineAttr);
        }

        // Pass 1: collect custom properties in cascade order + inline override.
        for (const auto& m : matched) {
            for (const auto& stmt : m.rule->statements) {
                if (stmt.kind == VssStatement::Kind::CustomProperty) {
                    customProps.insert(stmt.propertyName, stmt.propertyValue);
                }
            }
        }
        for (const auto& stmt : inlineStatements) {
            if (stmt.kind == VssStatement::Kind::CustomProperty) {
                customProps.insert(stmt.propertyName, stmt.propertyValue);
            }
        }

        // Pass 2: ordered modifier execution with reset; support + var()/attr() expansion.
        QStringList accumulatedModifiers;
        auto applyStatement = [&](const VssStatement& stmt) {
            if (stmt.kind == VssStatement::Kind::Reset) {
                accumulatedModifiers.clear();
            } else if (stmt.kind == VssStatement::Kind::Modifier) {
                ExpansionContext ctx{customProps, node.attributes, node.id, result.diagnostics, {}, LocalVssEngine::kMaxVarExpansionBytes, LocalVssEngine::kMaxVarExpansionSteps, false, false, false};
                bool cycleDetected = false;
                const QString expanded = expandValueFunctions(stmt.raw, ctx, 0, cycleDetected).trimmed();
                if (!expanded.isEmpty()) {
                    accumulatedModifiers.append(expanded);
                }
            }
        };

        for (const auto& m : matched) {
            for (const auto& stmt : m.rule->statements) {
                applyStatement(stmt);
            }
        }
        for (const auto& stmt : inlineStatements) {
            applyStatement(stmt);
        }

        result.customPropertiesByNode.insert(node.id, std::move(customProps));
        result.resolvedModifiersByNode.insert(node.id, std::move(accumulatedModifiers));
    }

    // Intern resolved modifiers into styleTable and emit SetInternedStyles / ClearStyles ops.
    QHash<QString, quint32> internTable;
    auto internModifier = [&](const QString& mod) -> quint32 {
        if (const auto it = internTable.constFind(mod); it != internTable.cend()) {
            return it.value();
        }
        const auto id = static_cast<quint32>(result.styleTable.size());
        result.styleTable.append(mod);
        internTable.insert(mod, id);
        return id;
    };

    for (const auto& entry : tree.nodes) {
        const SubtreeNode& node = *entry.node;
        if (node.kind != NodeKind::Element) {
            continue;
        }
        const QStringList newMods = result.resolvedModifiersByNode.value(node.id);
        if (previousModifiers != nullptr) {
            const QStringList prevMods = previousModifiers->value(node.id);
            if (newMods == prevMods) {
                continue;
            }
            if (newMods.isEmpty()) {
                result.styleOps.append(RenderOp::clearStyles(node.id));
                continue;
            }
        } else if (newMods.isEmpty()) {
            continue;
        }

        QVector<quint32> ids;
        ids.reserve(newMods.size());
        for (const QString& mod : newMods) {
            ids.append(internModifier(mod));
        }
        result.styleOps.append(RenderOp::setInternedStyles(node.id, std::move(ids)));
    }

    return result;
}

VssEngineResult LocalVssEngine::evaluateSources(
    const SubtreeNode& root,
    const QVector<VssStylesheetInput>& inputs,
    const ClientProfile& profile,
    const StylesheetFetcher& fetcher,
    const VssEvalState& state,
    const QHash<NodeId, QStringList>* previousModifiers) const {
    const ParsedVssStylesheet parsed = LocalVssParser::parseMultiple(
        inputs,
        fetcher,
        m_capabilities.dialect());
    return evaluate(root, parsed, profile, state, previousModifiers);
}

} // namespace fyre::bridge
