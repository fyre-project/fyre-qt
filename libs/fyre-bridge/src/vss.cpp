#include "fyre/bridge/vss.h"

#include "crane_wire_codec.h"

#include <QRegularExpression>

#include <algorithm>
#include <functional>

namespace fyre::bridge {

namespace {

bool isIdentChar(QChar ch) {
    return ch.isLetterOrNumber() || ch == u'_' || ch == u'-';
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
        if (trimmed.contains(u'(') && trimmed.endsWith(u')')) {
            return m_caps.probeSignature(trimmed);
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
                return arg.contains(u'(') ? m_caps.probeSignature(arg) : m_caps.hasModifier(arg);
            }
            if (funcName == QLatin1StringView("feature")) {
                return m_caps.hasFeature(arg);
            }
            if (funcName == QLatin1StringView("element")) {
                return m_caps.hasElement(arg);
            }
            const QString fullCall = m_input.mid(identStart, close + 1 - identStart).toString();
            if (m_caps.hasSignatureProbe()) {
                return m_caps.probeSignature(fullCall);
            }
            return m_caps.hasModifier(funcName) || m_caps.hasProperty(funcName);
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

std::optional<QString> resolveUrlViaCrane(const QString& rawUrl, const QString& baseUrl, bool allowData) {
    const QByteArray rawUtf8 = rawUrl.toUtf8();
    const QByteArray baseUtf8 = baseUrl.toUtf8();
    detail::OwnedCraneBytes resolved;
    const crane_mock_status status = crane_vss_resolve_url_ex(
        detail::asCraneBytes(rawUtf8),
        detail::asCraneBytes(baseUtf8),
        allowData,
        resolved.outPtr());
    if (status != CRANE_MOCK_OK) {
        return std::nullopt;
    }
    return resolved.toQString();
}

void collectImportTargetsAndTopLevelRules(
    const QString& cleanedCss,
    const QString& currentSourceId,
    const StylesheetFetcher& fetcher,
    const QString& dialect,
    QSet<QString>& activeImports,
    int importDepth,
    ParsedVssStylesheet& out) {
    qsizetype pos = 0;
    const qsizetype len = cleanedCss.size();
    int sourceOrder = static_cast<int>(out.rules.size()) + 1;

    while (pos < len) {
        while (pos < len && (cleanedCss[pos].isSpace() || cleanedCss[pos] == u';')) {
            ++pos;
        }
        if (pos >= len) {
            break;
        }

        qsizetype scan = pos;
        int parenDepth = 0;
        int bracketDepth = 0;
        QChar activeQuote;
        bool escaped = false;
        QChar term;

        while (scan < len) {
            const QChar ch = cleanedCss[scan];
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
            } else if (ch == u')' && parenDepth > 0) {
                --parenDepth;
            } else if (ch == u'[') {
                ++bracketDepth;
            } else if (ch == u']' && bracketDepth > 0) {
                --bracketDepth;
            } else if ((ch == u';' || ch == u'{') && parenDepth == 0 && bracketDepth == 0) {
                term = ch;
                break;
            }
            ++scan;
        }

        const QString prelude = cleanedCss.mid(pos, scan - pos).trimmed();
        if (term == u'{') {
            const qsizetype close = findMatchingDelimiter(cleanedCss, scan, u'{', u'}');
            pos = (close < 0) ? len : (close + 1);
            if (!prelude.isEmpty() && !prelude.startsWith(u'@')) {
                const QStringList selParts = prelude.split(u',', Qt::SkipEmptyParts);
                for (const QString& rawSel : selParts) {
                    if (auto parsedSel = LocalVssParser::parseSelector(rawSel); parsedSel.has_value()) {
                        VssRule rule;
                        rule.selector = std::move(*parsedSel);
                        rule.sourceOrder = sourceOrder++;
                        out.rules.append(std::move(rule));
                    }
                }
            }
            continue;
        }

        pos = (scan < len) ? (scan + 1) : len;
        if (!prelude.startsWith(QLatin1StringView("@import"), Qt::CaseInsensitive)) {
            continue;
        }

        const QString args = prelude.mid(7).trimmed();
        QString rawUrl;
        if (args.startsWith(QLatin1StringView("url("), Qt::CaseInsensitive)) {
            const qsizetype close = findMatchingDelimiter(args, 3, u'(', u')');
            if (close > 3) {
                rawUrl = unquoteString(QStringView(args).mid(4, close - 4));
            }
        } else if (!args.isEmpty() && (args.front() == u'"' || args.front() == u'\'')) {
            const QChar quote = args.front();
            qsizetype endQ = -1;
            bool qEsc = false;
            for (qsizetype k = 1; k < args.size(); ++k) {
                if (qEsc) {
                    qEsc = false;
                    continue;
                }
                if (args[k] == u'\\') {
                    qEsc = true;
                } else if (args[k] == quote) {
                    endQ = k;
                    break;
                }
            }
            if (endQ > 0) {
                rawUrl = unquoteString(QStringView(args).left(endQ + 1));
            }
        }

        if (rawUrl.isEmpty() || !fetcher) {
            continue;
        }
        const auto resolvedUrl = resolveUrlViaCrane(rawUrl, currentSourceId, false);
        if (!resolvedUrl.has_value()) {
            continue; // Crane's own parser emits VSS_UNSAFE_URL.
        }
        if (importDepth >= LocalVssParser::kMaxImportDepth || activeImports.contains(*resolvedUrl)) {
            continue; // Crane's StylesheetCompiler emits depth/cycle diagnostics.
        }

        const auto fetched = fetcher(*resolvedUrl);
        if (!fetched.has_value()) {
            continue;
        }
        if (classifyStylesheetContentType(fetched->contentType, dialect) != StylesheetContentTypeStatus::Accepted) {
            out.fetchedRegistry.insert(*resolvedUrl, *fetched);
            continue;
        }

        out.fetchedRegistry.insert(*resolvedUrl, *fetched);
        activeImports.insert(*resolvedUrl);
        const QString childClean = LocalVssParser::stripCommentsAndBom(fetched->content);
        collectImportTargetsAndTopLevelRules(
            childClean,
            *resolvedUrl,
            fetcher,
            dialect,
            activeImports,
            importDepth + 1,
            out);
        activeImports.remove(*resolvedUrl);
    }
}

void collectPreOrderElements(const SubtreeNode& node, QVector<const SubtreeNode*>& out) {
    if (node.kind == NodeKind::Element) {
        out.append(&node);
    }
    for (const auto& child : node.children) {
        collectPreOrderElements(child, out);
    }
}

void normalizeWireInlineStyleAttrCalls(detail::WireSubtreeNode& node) {
    for (auto& kv : node.attributes) {
        if (kv.key == QLatin1StringView("style")
            && kv.value.contains(QLatin1StringView("attr("), Qt::CaseInsensitive)) {
            kv.value = detail::normalizeUntypedVssAttrCalls(kv.value);
        }
    }
    for (auto& child : node.children) {
        normalizeWireInlineStyleAttrCalls(child);
    }
}

// Crane-mock recovers cyclic custom properties silently when a `var(--a, fallback)` succeeds.
// Detect cycles across custom-property definitions so `VSS_VAR_CYCLE` diagnostics stay visible.
std::optional<QString> findCyclicCustomProperty(const QStringList& cssSources) {
    static const QRegularExpression kDeclRe(
        QStringLiteral("(--[A-Za-z0-9_-]+)\\s*:\\s*([^;{}]+)"),
        QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression kVarRefRe(
        QStringLiteral("var\\(\\s*(--[A-Za-z0-9_-]+)"),
        QRegularExpression::CaseInsensitiveOption);

    QHash<QString, QSet<QString>> deps;
    for (const QString& css : cssSources) {
        auto it = kDeclRe.globalMatch(css);
        while (it.hasNext()) {
            const auto match = it.next();
            const QString prop = match.captured(1);
            const QString rhs = match.captured(2);
            auto refIt = kVarRefRe.globalMatch(rhs);
            while (refIt.hasNext()) {
                deps[prop].insert(refIt.next().captured(1));
            }
        }
    }

    QHash<QString, int> color; // 0=unvisited, 1=visiting, 2=done
    std::optional<QString> cycleProp;
    std::function<bool(const QString&)> dfs = [&](const QString& node) -> bool {
        color.insert(node, 1);
        const auto it = deps.constFind(node);
        if (it != deps.cend()) {
            for (const QString& next : it.value()) {
                const int st = color.value(next, 0);
                if (st == 1) {
                    cycleProp = next;
                    return true;
                }
                if (st == 0 && dfs(next)) {
                    return true;
                }
            }
        }
        color.insert(node, 2);
        return false;
    };

    for (auto it = deps.cbegin(); it != deps.cend(); ++it) {
        if (color.value(it.key(), 0) == 0 && dfs(it.key())) {
            return cycleProp;
        }
    }
    return std::nullopt;
}

bool runCraneVssResolve(
    const detail::WireVssResolveRequest& req,
    const DialectCapabilities* caps,
    detail::WireVssResolveResult& out) {
    detail::WireEncoder enc;
    enc.writeVssResolveRequest(req);

    detail::OwnedCraneBytes wireOut;
    const crane_supports_probe_fn probeFn = (caps != nullptr) ? &detail::craneSupportsProbeTrampoline : nullptr;
    void* probeCtx = const_cast<DialectCapabilities*>(caps);

    const crane_mock_status status = crane_vss_resolve(
        enc.view(),
        probeFn,
        probeCtx,
        wireOut.outPtr());
    if (status != CRANE_MOCK_OK) {
        return false;
    }

    detail::WireDecoder dec(wireOut.view());
    return dec.readVssResolveResult(out);
}

} // namespace

namespace detail {

bool craneSupportsProbeTrampoline(void* ctx, crane_bytes_t modifierStatement) {
    if (ctx == nullptr) {
        return false;
    }
    const auto* caps = static_cast<const DialectCapabilities*>(ctx);
    const QString stmt = fromCraneBytes(modifierStatement);
    if (caps->hasSignatureProbe()) {
        if (caps->probeSignature(stmt)) {
            return true;
        }
        // Only fall back to evaluateSupports for boolean/selector/feature queries (not bare modifier calls).
        const QString trimmed = stmt.trimmed();
        if (trimmed.startsWith(QLatin1StringView("feature("), Qt::CaseInsensitive)
            || trimmed.startsWith(QLatin1StringView("selector("), Qt::CaseInsensitive)
            || trimmed.startsWith(QLatin1StringView("element("), Qt::CaseInsensitive)
            || trimmed.startsWith(QLatin1StringView("modifier("), Qt::CaseInsensitive)
            || trimmed.contains(u':')) {
            return caps->evaluateSupports(trimmed);
        }
        return false;
    }
    return caps->evaluateSupports(stmt);
}

} // namespace detail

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
    return resolveUrlViaCrane(url.toString(), {}, true).has_value();
}

DialectCapabilities::DialectCapabilities(QString dialect)
    : m_dialect(std::move(dialect)) {}

DialectCapabilities DialectCapabilities::qtDefault() {
    DialectCapabilities caps{QString(kDialectName)};

    const QStringList modifiers = {
        QStringLiteral("padding"),
        QStringLiteral("margin"),
        QStringLiteral("margins"),
        QStringLiteral("spacing"),
        QStringLiteral("background"),
        QStringLiteral("foreground"),
        QStringLiteral("foreground-style"),
        QStringLiteral("color"),
        QStringLiteral("radius"),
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
        QStringLiteral("font-italic"),
        QStringLiteral("font-mono"),
        QStringLiteral("bold"),
        QStringLiteral("italic"),
        QStringLiteral("underline"),
        QStringLiteral("strikethrough"),
        QStringLiteral("line-limit"),
        QStringLiteral("kerning"),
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
        QStringLiteral("clip"),
        QStringLiteral("clipped"),
        QStringLiteral("visible"),
        QStringLiteral("scale"),
        QStringLiteral("scale-effect"),
        QStringLiteral("rotation"),
        QStringLiteral("rotation-effect"),
        QStringLiteral("offset"),
        QStringLiteral("z-index"),
        QStringLiteral("resizable"),
        QStringLiteral("aspect-ratio"),
        QStringLiteral("content-mode"),
        QStringLiteral("fill"),
        QStringLiteral("stroke"),
        QStringLiteral("stroke-border"),
        QStringLiteral("trim"),
    };
    for (const QString& m : modifiers) {
        caps.registerModifier(m);
        caps.registerProperty(m);
    }

    const QStringList features = {
        QStringLiteral("qt-quick"),
        QStringLiteral("qt-controls2"),
        QStringLiteral("wayland-layer-shell"),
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

    const QStringList elements = {
        QStringLiteral("ColumnLayout"), QStringLiteral("VStack"), QStringLiteral("RowLayout"),
        QStringLiteral("HStack"), QStringLiteral("GridLayout"), QStringLiteral("Flow"),
        QStringLiteral("ScrollView"), QStringLiteral("Spacer"), QStringLiteral("Divider"),
        QStringLiteral("Rectangle"), QStringLiteral("RoundedRectangle"), QStringLiteral("Circle"),
        QStringLiteral("Capsule"), QStringLiteral("Ellipse"), QStringLiteral("ZStack"),
        QStringLiteral("Card"), QStringLiteral("ElevatedCard"), QStringLiteral("OutlinedCard"),
        QStringLiteral("Surface"), QStringLiteral("Frame"), QStringLiteral("Box"),
        QStringLiteral("Group"), QStringLiteral("GroupBox"), QStringLiteral("Text"),
        QStringLiteral("Label"), QStringLiteral("Markdown"), QStringLiteral("Badge"),
        QStringLiteral("Tag"), QStringLiteral("Code"), QStringLiteral("Button"),
        QStringLiteral("TonalButton"), QStringLiteral("OutlinedButton"), QStringLiteral("TextButton"),
        QStringLiteral("IconButton"), QStringLiteral("TextField"), QStringLiteral("PasswordField"),
        QStringLiteral("TextArea"), QStringLiteral("Switch"), QStringLiteral("CheckBox"),
        QStringLiteral("RadioButton"), QStringLiteral("Slider"), QStringLiteral("SpinBox"),
        QStringLiteral("Stepper"), QStringLiteral("Picker"), QStringLiteral("ComboBox"),
        QStringLiteral("DatePicker"), QStringLiteral("ColorPicker"), QStringLiteral("Menu"),
        QStringLiteral("Gauge"), QStringLiteral("TabBar"), QStringLiteral("TabButton"),
        QStringLiteral("TabView"), QStringLiteral("ProgressBar"), QStringLiteral("BusyIndicator"),
        QStringLiteral("Image"), QStringLiteral("AsyncImage"), QStringLiteral("Icon"),
        QStringLiteral("FontFace"), QStringLiteral("AnimatedBox"), QStringLiteral("PhaseAnimator"),
        QStringLiteral("KeyframeAnimator"), QStringLiteral("AnimatedCounter"),
        QStringLiteral("AnimatedVisibility"), QStringLiteral("NavigationStack"),
        QStringLiteral("NavigationSplitView"), QStringLiteral("NavigationLink"),
        QStringLiteral("List"), QStringLiteral("Section"), QStringLiteral("Table"),
        QStringLiteral("Form"), QStringLiteral("LabeledContent"), QStringLiteral("DisclosureGroup"),
        QStringLiteral("LazyVStack"), QStringLiteral("LazyHStack"), QStringLiteral("LazyVGrid"),
        QStringLiteral("LazyHGrid"), QStringLiteral("HSplitView"), QStringLiteral("VSplitView"),
        QStringLiteral("ContentUnavailableView"), QStringLiteral("Link"),
        QStringLiteral("Modal"), QStringLiteral("Sheet"), QStringLiteral("Dialog"),
    };
    for (const QString& el : elements) {
        caps.registerElement(el);
    }

    caps.clearCache();
    return caps;
}

void DialectCapabilities::registerModifier(const QString& name) {
    const QString trimmed = name.trimmed();
    if (trimmed.isEmpty()) {
        return;
    }
    m_rawModifiers.insert(trimmed);
    m_modifiers.insert(trimmed.toLower());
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

void DialectCapabilities::registerElement(const QString& name) {
    const QString trimmed = name.trimmed();
    if (!trimmed.isEmpty()) {
        m_elements.insert(trimmed);
        clearCache();
    }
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

bool DialectCapabilities::hasElement(QStringView name) const {
    return m_elements.contains(name.trimmed().toString());
}

QStringList DialectCapabilities::supportedElements() const {
    QStringList out = m_elements.values();
    out.sort(Qt::CaseSensitive);
    return out;
}

QStringList DialectCapabilities::supportedModifiers() const {
    QStringList out = m_rawModifiers.values();
    out.sort(Qt::CaseSensitive);
    return out;
}

void DialectCapabilities::setSignatureProbe(SignatureProbe probe) {
    m_signatureProbe = std::move(probe);
    clearCache();
}

bool DialectCapabilities::probeSignature(QStringView modifierStatement) const {
    if (m_signatureProbe) {
        return m_signatureProbe(modifierStatement);
    }
    return evaluateSupports(modifierStatement);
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
    const QByteArray utf8 = source.toUtf8();
    detail::OwnedCraneBytes cleanOut;
    if (crane_vss_strip_comments(detail::asCraneBytes(utf8), cleanOut.outPtr()) != CRANE_MOCK_OK) {
        return {};
    }

    const QString zigClean = cleanOut.toQString();
    if (!source.contains(QLatin1StringView("/*"))) {
        return zigClean;
    }

    // Crane-mock replaces every `/* ... */` with a single `' '`. Preserve that space only
    // when both adjacent non-comment characters are identifier chars (`4px/*sep*/8px` -> `4px 8px`),
    // while keeping `Button/*no-space*/.primary` -> `Button.primary`.
    QStringView src = source;
    if (!src.isEmpty() && src.front() == QChar(0xFEFF)) {
        src = src.mid(1);
    }

    QString out;
    out.reserve(zigClean.size());
    qsizetype si = 0;
    qsizetype zi = 0;
    QChar activeQuote;
    bool escaped = false;

    while (si < src.size() && zi < zigClean.size()) {
        const QChar ch = src[si];
        if (escaped) {
            out.append(zigClean[zi++]);
            escaped = false;
            ++si;
            continue;
        }
        if (!activeQuote.isNull()) {
            out.append(zigClean[zi++]);
            if (ch == u'\\') {
                escaped = true;
            } else if (ch == activeQuote) {
                activeQuote = QChar();
            }
            ++si;
            continue;
        }
        if (ch == u'"' || ch == u'\'') {
            activeQuote = ch;
            out.append(zigClean[zi++]);
            ++si;
            continue;
        }
        if (ch == u'/' && si + 1 < src.size() && src[si + 1] == u'*') {
            qsizetype end = si + 2;
            while (end + 1 < src.size() && !(src[end] == u'*' && src[end + 1] == u'/')) {
                ++end;
            }
            const qsizetype after = (end + 1 < src.size()) ? (end + 2) : src.size();
            const QChar sep = zigClean[zi++];
            if (!out.isEmpty() && after < src.size()
                && isIdentChar(out.back()) && isIdentChar(src[after])) {
                out.append(sep);
            }
            si = after;
            continue;
        }
        out.append(zigClean[zi++]);
        ++si;
    }
    while (zi < zigClean.size()) {
        out.append(zigClean[zi++]);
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
    const QByteArray utf8 = inlineStyle.toUtf8();
    if (utf8.trimmed().isEmpty()) {
        return result;
    }

    detail::OwnedCraneBytes wireOut;
    if (crane_vss_parse_inline_style(detail::asCraneBytes(utf8), wireOut.outPtr()) != CRANE_MOCK_OK) {
        return result;
    }

    detail::WireDecoder dec(wireOut.view());
    detail::WireVssInlineStyle parsed;
    if (!dec.readVssInlineStyle(parsed)) {
        return result;
    }

    result.reserve(parsed.customProperties.size() + parsed.statements.size());
    for (const auto& cp : parsed.customProperties) {
        result.append(VssStatement::customProperty(cp.key, cp.value));
    }
    for (const auto& [isReset, stmt] : parsed.statements) {
        if (isReset) {
            result.append(VssStatement::reset());
        } else {
            result.append(VssStatement::modifier(stmt));
        }
    }
    return result;
}

bool LocalVssParser::evaluateMediaQuery(QStringView query, const ClientProfile& profile) {
    const QString trimmed = query.trimmed().toString();
    if (trimmed.isEmpty()) {
        return true;
    }

    detail::WireVssResolveRequest req;
    req.root.id = 1;
    req.root.kind = detail::WireNodeKind::Element;
    req.root.tagName = QStringLiteral("Probe");

    const QString probeCss = QStringLiteral("@media %1 { Probe { m(); } }").arg(trimmed);
    req.stylesheets.append(detail::WireStylesheetSource{
        QStringLiteral("<media-probe>"),
        QString(kVssMediaType),
        probeCss,
    });
    req.viewportWidth = static_cast<double>(profile.width);
    req.viewportHeight = static_cast<double>(profile.height);
    req.scaleFactor = profile.scale;
    req.colorScheme = (profile.colorScheme == ColorScheme::Dark) ? 1u : 0u;
    req.reducedMotion = profile.reducedMotion;
    req.highContrast = false;
    req.profile = detail::toWireClientProfile(profile);
    req.capabilities.dialect = profile.dialect.isEmpty() ? QString(kDialectName) : profile.dialect;

    detail::WireVssResolveResult res;
    if (!runCraneVssResolve(req, nullptr, res)) {
        return false;
    }
    const auto it = res.nodeStyleIndices.constFind(1);
    return it != res.nodeStyleIndices.cend() && !it.value().isEmpty();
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
    ParsedVssStylesheet out;
    const QString effectiveDialect = dialect.isEmpty() ? QString(kDialectName) : dialect;

    for (const auto& input : inputs) {
        const auto ctStatus = classifyStylesheetContentType(input.contentType, effectiveDialect);
        if (ctStatus == StylesheetContentTypeStatus::DialectMismatch) {
            const Diagnostic diag{
                DiagnosticSeverity::Info,
                QStringLiteral("VSS_DIALECT_MISMATCH"),
                QStringLiteral("Skipping stylesheet '%1' with mismatched Content-Type '%2'.")
                    .arg(input.sourceId.isEmpty() ? QStringLiteral("<inline>") : input.sourceId,
                         input.contentType),
                std::nullopt,
            };
            out.filterDiagnostics.append(diag);
            out.diagnostics.append(diag);
            continue;
        }
        if (ctStatus == StylesheetContentTypeStatus::Unsupported) {
            const Diagnostic diag{
                DiagnosticSeverity::Warning,
                QStringLiteral("VSS_UNSUPPORTED_CONTENT_TYPE"),
                QStringLiteral("Skipping stylesheet '%1' with unsupported Content-Type '%2'.")
                    .arg(input.sourceId.isEmpty() ? QStringLiteral("<inline>") : input.sourceId,
                         input.contentType),
                std::nullopt,
            };
            out.filterDiagnostics.append(diag);
            out.diagnostics.append(diag);
            continue;
        }

        out.rawInputs.append(input);

        QSet<QString> activeImports;
        if (!input.sourceId.isEmpty()) {
            activeImports.insert(input.sourceId);
        }
        const QString cleaned = stripCommentsAndBom(input.content);
        collectImportTargetsAndTopLevelRules(
            cleaned,
            input.sourceId,
            fetcher,
            effectiveDialect,
            activeImports,
            0,
            out);
    }

    if (out.rawInputs.isEmpty()) {
        return out;
    }

    // Run Crane's authoritative VSS parser + StylesheetCompiler on the collected sheets
    // to harvest diagnostics (@import cycle/depth, unsafe URLs, nesting limit) and @font-face rules.
    detail::WireVssResolveRequest req;
    req.root.id = 1;
    req.root.kind = detail::WireNodeKind::Element;
    req.root.tagName = QStringLiteral("Probe");

    for (const auto& input : out.rawInputs) {
        req.stylesheets.append(detail::WireStylesheetSource{
            input.sourceId,
            input.contentType.isEmpty() ? std::optional<QString>(QString(kVssMediaType))
                                        : std::optional<QString>(input.contentType),
            input.content,
        });
    }
    for (auto it = out.fetchedRegistry.cbegin(); it != out.fetchedRegistry.cend(); ++it) {
        req.registry.append({
            it.key(),
            detail::WireStylesheetSource{
                it.key(),
                it.value().contentType.isEmpty() ? std::optional<QString>(QString(kVssMediaType))
                                                 : std::optional<QString>(it.value().contentType),
                it.value().content,
            },
        });
    }

    const ClientProfile defaultProf = ClientProfile::omarchyDefault();
    const DialectCapabilities defaultCaps = DialectCapabilities::qtDefault();
    req.viewportWidth = static_cast<double>(defaultProf.width);
    req.viewportHeight = static_cast<double>(defaultProf.height);
    req.scaleFactor = defaultProf.scale;
    req.colorScheme = (defaultProf.colorScheme == ColorScheme::Dark) ? 1u : 0u;
    req.reducedMotion = defaultProf.reducedMotion;
    req.profile = detail::toWireClientProfile(defaultProf);
    req.capabilities = detail::toWireDialectCapabilities(defaultCaps);
    req.capabilities.dialect = effectiveDialect;

    detail::WireVssResolveResult probeRes;
    if (runCraneVssResolve(req, &defaultCaps, probeRes)) {
        for (const auto& ff : probeRes.fontFaces) {
            out.fontFaces.append(VssFontFaceRule{detail::fromWireFontFace(ff), {}, {}});
        }
        for (const auto& diag : probeRes.diagnostics) {
            out.diagnostics.append(detail::mapCraneVssDiagnostic(diag));
        }
    }

    return out;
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
    result.diagnostics.append(stylesheet.filterDiagnostics);

    detail::WireVssResolveRequest req;
    req.root = detail::toWireSubtreeNode(root, &state);
    normalizeWireInlineStyleAttrCalls(req.root);

    QStringList allCssForCycleCheck;
    for (const auto& input : stylesheet.rawInputs) {
        if (!input.media.trimmed().isEmpty()
            && !LocalVssParser::evaluateMediaQuery(input.media, profile)) {
            continue;
        }
        const QString normalized = detail::normalizeUntypedVssAttrCalls(input.content);
        allCssForCycleCheck.append(normalized);
        req.stylesheets.append(detail::WireStylesheetSource{
            input.sourceId,
            input.contentType.isEmpty() ? std::optional<QString>(QString(kVssMediaType))
                                        : std::optional<QString>(input.contentType),
            normalized,
        });
    }
    for (auto it = stylesheet.fetchedRegistry.cbegin(); it != stylesheet.fetchedRegistry.cend(); ++it) {
        const QString normalized = detail::normalizeUntypedVssAttrCalls(it.value().content);
        allCssForCycleCheck.append(normalized);
        req.registry.append({
            it.key(),
            detail::WireStylesheetSource{
                it.key(),
                it.value().contentType.isEmpty() ? std::optional<QString>(QString(kVssMediaType))
                                                 : std::optional<QString>(it.value().contentType),
                normalized,
            },
        });
    }

    req.viewportWidth = static_cast<double>(profile.width);
    req.viewportHeight = static_cast<double>(profile.height);
    req.scaleFactor = profile.scale;
    req.colorScheme = (profile.colorScheme == ColorScheme::Dark) ? 1u : 0u;
    req.reducedMotion = profile.reducedMotion;
    req.highContrast = false;
    req.profile = detail::toWireClientProfile(profile);
    req.capabilities = detail::toWireDialectCapabilities(m_capabilities);

    detail::WireVssResolveResult wireRes;
    if (!runCraneVssResolve(req, &m_capabilities, wireRes)) {
        return result;
    }

    bool sawCycleDiag = false;
    for (const auto& diag : wireRes.diagnostics) {
        Diagnostic mapped = detail::mapCraneVssDiagnostic(diag);
        if (mapped.code == QLatin1StringView("VSS_VAR_CYCLE")) {
            sawCycleDiag = true;
        }
        result.diagnostics.append(std::move(mapped));
    }

    if (!sawCycleDiag) {
        if (const auto cyclicProp = findCyclicCustomProperty(allCssForCycleCheck); cyclicProp.has_value()) {
            result.diagnostics.append(Diagnostic{
                DiagnosticSeverity::Warning,
                QStringLiteral("VSS_VAR_CYCLE"),
                QStringLiteral("Cyclic custom property reference detected for '%1'.").arg(*cyclicProp),
                std::nullopt,
            });
        }
    }

    result.activeFontFaces.reserve(wireRes.fontFaces.size());
    for (const auto& ff : wireRes.fontFaces) {
        result.activeFontFaces.append(detail::fromWireFontFace(ff));
    }

    QVector<const SubtreeNode*> elements;
    collectPreOrderElements(root, elements);

    for (const SubtreeNode* elem : elements) {
        QStringList resolved;
        if (const auto it = wireRes.nodeStyleIndices.constFind(elem->id); it != wireRes.nodeStyleIndices.cend()) {
            resolved.reserve(it.value().size());
            for (uint32_t idx : it.value()) {
                if (static_cast<qsizetype>(idx) < wireRes.styleTable.size()) {
                    resolved.append(wireRes.styleTable[static_cast<qsizetype>(idx)]);
                }
            }
        }
        result.resolvedModifiersByNode.insert(elem->id, std::move(resolved));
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

    for (const SubtreeNode* elem : elements) {
        const QStringList newMods = result.resolvedModifiersByNode.value(elem->id);
        if (previousModifiers != nullptr) {
            const QStringList prevMods = previousModifiers->value(elem->id);
            if (newMods == prevMods) {
                continue;
            }
            if (newMods.isEmpty()) {
                result.styleOps.append(RenderOp::clearStyles(elem->id));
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
        result.styleOps.append(RenderOp::setInternedStyles(elem->id, std::move(ids)));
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
