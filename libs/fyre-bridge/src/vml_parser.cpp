#include "fyre/bridge/vml_parser.h"

#include <QRegularExpression>
#include <QXmlStreamReader>
#include <QXmlStreamWriter>

namespace fyre::bridge {

namespace {

bool startsWithCaseInsensitive(QStringView haystack, qsizetype offset, QLatin1StringView needle) {
    if (offset < 0 || offset + needle.size() > haystack.size()) {
        return false;
    }
    return haystack.mid(offset, needle.size()).compare(needle, Qt::CaseInsensitive) == 0;
}

bool isWhitespaceOnly(QStringView text) {
    for (QChar ch : text) {
        if (!ch.isSpace()) {
            return false;
        }
    }
    return true;
}

struct SanitizedPrologResult {
    bool ok = false;
    QString sanitizedXml;
    QString doctype;
    QVector<Diagnostic> diagnostics;
};

SanitizedPrologResult scanAndSanitizeProlog(QStringView rawInput) {
    SanitizedPrologResult result;
    QString source = rawInput.toString();

    if (!source.isEmpty() && source.front() == QChar(0xFEFF)) {
        source.remove(0, 1);
    }

    if (source.trimmed().isEmpty()) {
        result.diagnostics.append(Diagnostic{
            DiagnosticSeverity::Error,
            QStringLiteral("VML_PARSE_ERROR"),
            QStringLiteral("VML input is empty."),
            std::nullopt,
        });
        return result;
    }

    QString sanitized = source;
    bool seenDoctype = false;
    bool seenRootElement = false;
    qsizetype i = 0;
    const qsizetype len = source.size();
    const QStringView view(source);

    while (i < len) {
        const qsizetype lt = source.indexOf(u'<', i);
        if (lt < 0) {
            break;
        }

        // Comment: <!-- ... -->
        if (startsWithCaseInsensitive(view, lt, QLatin1StringView("<!--"))) {
            const qsizetype endComment = source.indexOf(QStringLiteral("-->"), lt + 4);
            if (endComment < 0) {
                result.diagnostics.append(Diagnostic{
                    DiagnosticSeverity::Error,
                    QStringLiteral("VML_PARSE_ERROR"),
                    QStringLiteral("Unterminated XML comment."),
                    std::nullopt,
                });
                return result;
            }
            i = endComment + 3;
            continue;
        }

        // CDATA: <![CDATA[ ... ]]>
        if (startsWithCaseInsensitive(view, lt, QLatin1StringView("<![CDATA["))) {
            const qsizetype endCdata = source.indexOf(QStringLiteral("]]>"), lt + 9);
            if (endCdata < 0) {
                result.diagnostics.append(Diagnostic{
                    DiagnosticSeverity::Error,
                    QStringLiteral("VML_PARSE_ERROR"),
                    QStringLiteral("Unterminated CDATA section."),
                    std::nullopt,
                });
                return result;
            }
            i = endCdata + 3;
            continue;
        }

        // Processing instruction / XML declaration: <? ... ?>
        if (lt + 1 < len && source[lt + 1] == u'?') {
            const qsizetype endPi = source.indexOf(QStringLiteral("?>"), lt + 2);
            if (endPi < 0) {
                result.diagnostics.append(Diagnostic{
                    DiagnosticSeverity::Error,
                    QStringLiteral("VML_PARSE_ERROR"),
                    QStringLiteral("Unterminated XML processing instruction."),
                    std::nullopt,
                });
                return result;
            }
            i = endPi + 2;
            continue;
        }

        // Markup declaration: <! ... >
        if (lt + 1 < len && source[lt + 1] == u'!') {
            if (startsWithCaseInsensitive(view, lt, QLatin1StringView("<!ENTITY"))
                || startsWithCaseInsensitive(view, lt, QLatin1StringView("<!ATTLIST"))
                || startsWithCaseInsensitive(view, lt, QLatin1StringView("<!ELEMENT"))
                || startsWithCaseInsensitive(view, lt, QLatin1StringView("<!NOTATION"))) {
                result.diagnostics.append(Diagnostic{
                    DiagnosticSeverity::Error,
                    QStringLiteral("VML_SECURITY_ERROR"),
                    QStringLiteral("Forbidden XML DTD declaration detected (ENTITY/ATTLIST/ELEMENT/NOTATION)."),
                    std::nullopt,
                });
                return result;
            }

            if (startsWithCaseInsensitive(view, lt, QLatin1StringView("<!DOCTYPE"))) {
                if (seenRootElement) {
                    result.diagnostics.append(Diagnostic{
                        DiagnosticSeverity::Error,
                        QStringLiteral("VML_SECURITY_ERROR"),
                        QStringLiteral("DOCTYPE declaration is only permitted in the document prolog."),
                        std::nullopt,
                    });
                    return result;
                }
                if (seenDoctype) {
                    result.diagnostics.append(Diagnostic{
                        DiagnosticSeverity::Error,
                        QStringLiteral("VML_SECURITY_ERROR"),
                        QStringLiteral("Duplicate DOCTYPE declaration is not permitted."),
                        std::nullopt,
                    });
                    return result;
                }

                // Scan for end of DOCTYPE while watching for forbidden internal subsets '[' or quotes.
                qsizetype pos = lt + 9;
                if (pos >= len || !source[pos].isSpace()) {
                    result.diagnostics.append(Diagnostic{
                        DiagnosticSeverity::Error,
                        QStringLiteral("VML_SECURITY_ERROR"),
                        QStringLiteral("Malformed DOCTYPE declaration."),
                        std::nullopt,
                    });
                    return result;
                }

                qsizetype gt = -1;
                for (qsizetype p = pos; p < len; ++p) {
                    const QChar ch = source[p];
                    if (ch == u'[') {
                        result.diagnostics.append(Diagnostic{
                            DiagnosticSeverity::Error,
                            QStringLiteral("VML_SECURITY_ERROR"),
                            QStringLiteral("DOCTYPE internal DTD subset is forbidden."),
                            std::nullopt,
                        });
                        return result;
                    }
                    if (ch == u'"' || ch == u'\'') {
                        result.diagnostics.append(Diagnostic{
                            DiagnosticSeverity::Error,
                            QStringLiteral("VML_SECURITY_ERROR"),
                            QStringLiteral("External DTD identifiers/literals in DOCTYPE are forbidden."),
                            std::nullopt,
                        });
                        return result;
                    }
                    if (ch == u'>') {
                        gt = p;
                        break;
                    }
                }

                if (gt < 0) {
                    result.diagnostics.append(Diagnostic{
                        DiagnosticSeverity::Error,
                        QStringLiteral("VML_PARSE_ERROR"),
                        QStringLiteral("Unterminated DOCTYPE declaration."),
                        std::nullopt,
                    });
                    return result;
                }

                const QString body = source.mid(pos, gt - pos).trimmed();
                static const QRegularExpression kWhitespace(QStringLiteral("\\s+"));
                const QStringList tokens = body.split(kWhitespace, Qt::SkipEmptyParts);
                for (const QString& tok : tokens) {
                    const QString upper = tok.toUpper();
                    if (upper == QLatin1StringView("SYSTEM") || upper == QLatin1StringView("PUBLIC")) {
                        result.diagnostics.append(Diagnostic{
                            DiagnosticSeverity::Error,
                            QStringLiteral("VML_SECURITY_ERROR"),
                            QStringLiteral("External DTD SYSTEM/PUBLIC declaration is forbidden."),
                            std::nullopt,
                        });
                        return result;
                    }
                }

                if (tokens.size() != 1) {
                    result.diagnostics.append(Diagnostic{
                        DiagnosticSeverity::Error,
                        QStringLiteral("VML_SECURITY_ERROR"),
                        QStringLiteral("Unsupported DOCTYPE declaration: '%1'.").arg(body),
                        std::nullopt,
                    });
                    return result;
                }

                const QString loweredDoctype = tokens.first().toLower();
                if (loweredDoctype != QLatin1StringView("qt+vml")
                    && loweredDoctype != QLatin1StringView("vml")) {
                    result.diagnostics.append(Diagnostic{
                        DiagnosticSeverity::Error,
                        QStringLiteral("VML_SECURITY_ERROR"),
                        QStringLiteral("Unsupported VML doctype '%1'; expected 'qt+vml' or 'vml'.")
                            .arg(tokens.first()),
                        std::nullopt,
                    });
                    return result;
                }

                seenDoctype = true;
                result.doctype = loweredDoctype;

                // Replace the validated <!doctype ...> span with spaces (preserving newlines)
                // because XML 1.0 Name rules forbid '+' in DOCTYPE names when read by QXmlStreamReader.
                for (qsizetype p = lt; p <= gt; ++p) {
                    if (sanitized[p] != u'\n' && sanitized[p] != u'\r') {
                        sanitized[p] = u' ';
                    }
                }

                i = gt + 1;
                continue;
            }

            result.diagnostics.append(Diagnostic{
                DiagnosticSeverity::Error,
                QStringLiteral("VML_SECURITY_ERROR"),
                QStringLiteral("Forbidden XML declaration construct detected."),
                std::nullopt,
            });
            return result;
        }

        // Start or end tag
        if (lt + 1 < len && source[lt + 1] != u'/') {
            seenRootElement = true;
        }
        i = lt + 1;
    }

    result.ok = true;
    result.sanitizedXml = std::move(sanitized);
    return result;
}

class DomBuilder {
public:
    explicit DomBuilder(QXmlStreamReader& reader, NodeId startNodeId, QVector<Diagnostic>& diagnostics)
        : m_reader(reader)
        , m_nextId(startNodeId == kInvalidNodeId ? 1 : startNodeId)
        , m_diagnostics(diagnostics) {}

    [[nodiscard]] NodeId nextId() const { return m_nextId; }

    std::optional<SubtreeNode> parseElement(bool preserveSpaceInherited = false) {
        if (m_reader.tokenType() != QXmlStreamReader::StartElement) {
            return std::nullopt;
        }

        SubtreeNode node;
        node.id = m_nextId++;
        node.kind = NodeKind::Element;
        node.tag = m_reader.qualifiedName().toString();

        bool preserveSpace = preserveSpaceInherited;
        for (const QXmlStreamAttribute& attr : m_reader.attributes()) {
            const QString attrName = attr.qualifiedName().toString();
            const QString attrValue = attr.value().toString();
            node.attributes.insert(attrName, attrValue);
            if (attrName == QLatin1StringView("xml:space")) {
                preserveSpace = (attrValue == QLatin1StringView("preserve"));
            }
        }

        while (!m_reader.atEnd()) {
            const auto token = m_reader.readNext();
            if (token == QXmlStreamReader::DTD || token == QXmlStreamReader::EntityReference) {
                m_diagnostics.append(Diagnostic{
                    DiagnosticSeverity::Error,
                    QStringLiteral("VML_SECURITY_ERROR"),
                    QStringLiteral("DTD or custom entity reference rejected by VML parser."),
                    std::nullopt,
                });
                return std::nullopt;
            }
            if (token == QXmlStreamReader::StartElement) {
                auto child = parseElement(preserveSpace);
                if (!child.has_value()) {
                    return std::nullopt;
                }
                node.children.append(std::move(*child));
            } else if (token == QXmlStreamReader::Characters) {
                const QString text = m_reader.text().toString();
                if (preserveSpace || !isWhitespaceOnly(text)) {
                    SubtreeNode textNode;
                    textNode.id = m_nextId++;
                    textNode.kind = NodeKind::Text;
                    textNode.text = text;
                    node.children.append(std::move(textNode));
                }
            } else if (token == QXmlStreamReader::EndElement) {
                return node;
            } else if (token == QXmlStreamReader::Invalid) {
                return std::nullopt;
            }
        }

        return std::nullopt;
    }

    QString readElementTextContent() {
        QString content;
        while (!m_reader.atEnd()) {
            const auto token = m_reader.readNext();
            if (token == QXmlStreamReader::DTD || token == QXmlStreamReader::EntityReference) {
                m_diagnostics.append(Diagnostic{
                    DiagnosticSeverity::Error,
                    QStringLiteral("VML_SECURITY_ERROR"),
                    QStringLiteral("DTD or custom entity reference rejected by VML parser."),
                    std::nullopt,
                });
                return {};
            }
            if (token == QXmlStreamReader::Characters) {
                content.append(m_reader.text());
            } else if (token == QXmlStreamReader::StartElement) {
                // Skip unexpected nested elements inside text-only head nodes cleanly.
                m_reader.skipCurrentElement();
            } else if (token == QXmlStreamReader::EndElement || token == QXmlStreamReader::Invalid) {
                break;
            }
        }
        return content;
    }

    bool parseHead(VmlHeadMetadata& head) {
        while (!m_reader.atEnd()) {
            const auto token = m_reader.readNext();
            if (token == QXmlStreamReader::DTD || token == QXmlStreamReader::EntityReference) {
                m_diagnostics.append(Diagnostic{
                    DiagnosticSeverity::Error,
                    QStringLiteral("VML_SECURITY_ERROR"),
                    QStringLiteral("DTD or custom entity reference rejected in <head>."),
                    std::nullopt,
                });
                return false;
            }
            if (token == QXmlStreamReader::EndElement) {
                return true;
            }
            if (token == QXmlStreamReader::Invalid) {
                return false;
            }
            if (token != QXmlStreamReader::StartElement) {
                continue;
            }

            const QString tag = m_reader.qualifiedName().toString();
            const auto attrs = m_reader.attributes();

            if (tag == QLatin1StringView("title")) {
                head.title = readElementTextContent().trimmed();
            } else if (tag == QLatin1StringView("link")) {
                VmlStylesheetLink link;
                link.rel = attrs.value(QStringLiteral("rel")).toString();
                link.type = attrs.value(QStringLiteral("type")).toString();
                link.href = attrs.value(QStringLiteral("href")).toString();
                link.media = attrs.value(QStringLiteral("media")).toString();
                head.links.append(link);
                if (link.isStylesheet()) {
                    head.styleSources.append(VmlStyleSource{link});
                }
                m_reader.skipCurrentElement();
            } else if (tag == QLatin1StringView("style")) {
                VmlInlineStyle style;
                style.type = attrs.value(QStringLiteral("type")).toString();
                style.media = attrs.value(QStringLiteral("media")).toString();
                style.content = readElementTextContent();
                head.inlineStyles.append(style);
                head.styleSources.append(VmlStyleSource{style});
            } else if (tag == QLatin1StringView("meta")) {
                const QString name = attrs.value(QStringLiteral("name")).toString();
                const QString content = attrs.value(QStringLiteral("content")).toString();
                if (!name.isEmpty()) {
                    head.meta.insert(name, content);
                }
                m_reader.skipCurrentElement();
            } else if (tag == QLatin1StringView("FontFace")) {
                FontFaceDescriptor ff;
                ff.family = attrs.value(QStringLiteral("family")).toString();
                ff.src = attrs.value(QStringLiteral("src")).toString();
                ff.weight = attrs.value(QStringLiteral("weight")).toString();
                ff.style = attrs.value(QStringLiteral("style")).toString();
                ff.display = attrs.value(QStringLiteral("display")).toString();
                head.fontFaces.append(std::move(ff));
                m_reader.skipCurrentElement();
            } else if (tag == QLatin1StringView("template")) {
                const QString nameAttr = attrs.value(QStringLiteral("name")).toString();
                const QString presAttr = attrs.value(QStringLiteral("presentation")).toString();
                const auto kind = lifecycleTemplateKindFromString(nameAttr);

                // Parse children inside <template> with local sequential IDs starting at 1
                // so the template subtree is self-contained when rendered independently.
                DomBuilder templateBuilder(m_reader, 1, m_diagnostics);
                QVector<SubtreeNode> children;
                while (!m_reader.atEnd()) {
                    const auto t = m_reader.readNext();
                    if (t == QXmlStreamReader::EndElement) {
                        break;
                    }
                    if (t == QXmlStreamReader::Invalid) {
                        return false;
                    }
                    if (t == QXmlStreamReader::StartElement) {
                        auto child = templateBuilder.parseElement();
                        if (!child.has_value()) {
                            return false;
                        }
                        children.append(std::move(*child));
                    } else if (t == QXmlStreamReader::Characters) {
                        const QString txt = m_reader.text().toString();
                        if (!isWhitespaceOnly(txt)) {
                            SubtreeNode textNode;
                            textNode.id = templateBuilder.m_nextId++;
                            textNode.kind = NodeKind::Text;
                            textNode.text = txt;
                            children.append(std::move(textNode));
                        }
                    }
                }

                if (!kind.has_value()) {
                    m_diagnostics.append(Diagnostic{
                        DiagnosticSeverity::Warning,
                        QStringLiteral("VML_UNKNOWN_LIFECYCLE_TEMPLATE"),
                        QStringLiteral("Unknown lifecycle template name '%1'.").arg(nameAttr),
                        std::nullopt,
                    });
                    continue;
                }

                LifecycleTemplate tmpl;
                tmpl.kind = *kind;
                tmpl.sourceTier = LifecycleTemplateTier::LiveHead;
                if (!presAttr.isEmpty()) {
                    const auto parsedPres = lifecyclePresentationFromString(presAttr);
                    if (parsedPres.has_value()) {
                        tmpl.presentation = *parsedPres;
                    } else {
                        m_diagnostics.append(Diagnostic{
                            DiagnosticSeverity::Warning,
                            QStringLiteral("VML_UNKNOWN_LIFECYCLE_PRESENTATION"),
                            QStringLiteral("Unknown lifecycle presentation '%1'; defaulting to 'automatic'.")
                                .arg(presAttr),
                            std::nullopt,
                        });
                    }
                }

                if (children.size() == 1) {
                    tmpl.parsedRoot = children.first();
                    tmpl.vmlMarkup = VmlParser::serializeSubtreeToXml(*tmpl.parsedRoot);
                } else if (!children.isEmpty()) {
                    SubtreeNode frag;
                    frag.id = templateBuilder.m_nextId++;
                    frag.kind = NodeKind::Fragment;
                    frag.children = std::move(children);
                    tmpl.vmlMarkup = VmlParser::serializeSubtreeToXml(frag);
                    tmpl.parsedRoot = std::move(frag);
                }

                head.lifecycleTemplates.append(std::move(tmpl));
            } else {
                m_reader.skipCurrentElement();
            }

            if (m_reader.hasError()) {
                return false;
            }
        }
        return false;
    }

private:
    QXmlStreamReader& m_reader;
    NodeId m_nextId;
    QVector<Diagnostic>& m_diagnostics;
};

void writeSubtreeNode(QXmlStreamWriter& writer, const SubtreeNode& node) {
    if (node.kind == NodeKind::Text) {
        writer.writeCharacters(node.text);
        return;
    }
    if (node.kind == NodeKind::Fragment) {
        for (const auto& child : node.children) {
            writeSubtreeNode(writer, child);
        }
        return;
    }
    writer.writeStartElement(node.tag);
    for (auto it = node.attributes.cbegin(); it != node.attributes.cend(); ++it) {
        writer.writeAttribute(it.key(), it.value());
    }
    for (const auto& child : node.children) {
        writeSubtreeNode(writer, child);
    }
    writer.writeEndElement();
}

} // namespace

bool VmlStylesheetLink::isStylesheet() const {
    static const QRegularExpression kWhitespace(QStringLiteral("\\s+"));
    const QStringList relTokens = rel.trimmed().toLower().split(kWhitespace, Qt::SkipEmptyParts);
    return relTokens.contains(QStringLiteral("stylesheet"));
}

VmlParseResult VmlParser::parse(QStringView vmlSource, NodeId startNodeId) {
    VmlParseResult result;

    const SanitizedPrologResult prolog = scanAndSanitizeProlog(vmlSource);
    result.diagnostics.append(prolog.diagnostics);
    if (!prolog.ok) {
        return result;
    }

    QXmlStreamReader reader(prolog.sanitizedXml);
    reader.setNamespaceProcessing(false);
    reader.setEntityExpansionLimit(1);

    ParsedVmlDocument doc;
    doc.doctype = prolog.doctype;

    bool foundFirstElement = false;
    DomBuilder builder(reader, startNodeId, result.diagnostics);

    while (!reader.atEnd()) {
        const auto token = reader.readNext();
        if (token == QXmlStreamReader::DTD || token == QXmlStreamReader::EntityReference) {
            result.diagnostics.append(Diagnostic{
                DiagnosticSeverity::Error,
                QStringLiteral("VML_SECURITY_ERROR"),
                QStringLiteral("DTD or custom entity reference rejected by VML parser."),
                std::nullopt,
            });
            return result;
        }
        if (token == QXmlStreamReader::StartElement) {
            foundFirstElement = true;
            const QString rootTag = reader.qualifiedName().toString();
            if (rootTag == QLatin1StringView("vml")) {
                doc.isFragment = false;
                bool hasBody = false;
                QVector<SubtreeNode> directChildren;

                while (!reader.atEnd()) {
                    const auto childToken = reader.readNext();
                    if (childToken == QXmlStreamReader::EndElement) {
                        break;
                    }
                    if (childToken == QXmlStreamReader::Invalid) {
                        break;
                    }
                    if (childToken == QXmlStreamReader::StartElement) {
                        const QString sectionTag = reader.qualifiedName().toString();
                        if (sectionTag == QLatin1StringView("head")) {
                            if (!builder.parseHead(doc.head)) {
                                break;
                            }
                        } else if (sectionTag == QLatin1StringView("body")) {
                            auto bodyNode = builder.parseElement();
                            if (!bodyNode.has_value()) {
                                break;
                            }
                            doc.root = std::move(*bodyNode);
                            hasBody = true;
                        } else {
                            auto node = builder.parseElement();
                            if (!node.has_value()) {
                                break;
                            }
                            directChildren.append(std::move(*node));
                        }
                    }
                }

                if (!hasBody) {
                    if (directChildren.size() == 1) {
                        doc.root = std::move(directChildren.first());
                    } else {
                        SubtreeNode body;
                        body.id = builder.nextId();
                        body.kind = directChildren.isEmpty() ? NodeKind::Element : NodeKind::Fragment;
                        if (directChildren.isEmpty()) {
                            body.tag = QStringLiteral("body");
                        }
                        body.children = std::move(directChildren);
                        doc.root = std::move(body);
                    }
                }
            } else {
                doc.isFragment = true;
                auto rootNode = builder.parseElement();
                if (rootNode.has_value()) {
                    doc.root = std::move(*rootNode);
                }
            }
        }
    }

    if (reader.hasError()) {
        result.diagnostics.append(Diagnostic{
            DiagnosticSeverity::Error,
            QStringLiteral("VML_PARSE_ERROR"),
            QStringLiteral("XML parse error at line %1, column %2: %3")
                .arg(reader.lineNumber())
                .arg(reader.columnNumber())
                .arg(reader.errorString()),
            std::nullopt,
        });
        return result;
    }

    // Check if any security error diagnostic was emitted while building DOM.
    for (const auto& diag : result.diagnostics) {
        if (diag.severity == DiagnosticSeverity::Error) {
            return result;
        }
    }

    if (!foundFirstElement) {
        result.diagnostics.append(Diagnostic{
            DiagnosticSeverity::Error,
            QStringLiteral("VML_PARSE_ERROR"),
            QStringLiteral("No root element found in VML input."),
            std::nullopt,
        });
        return result;
    }

    doc.nextNodeId = std::max(builder.nextId(), doc.root.id + 1);
    result.ok = true;
    result.document = std::move(doc);
    return result;
}

QString VmlParser::serializeSubtreeToXml(const SubtreeNode& node) {
    QString xml;
    QXmlStreamWriter writer(&xml);
    writer.setAutoFormatting(false);
    writeSubtreeNode(writer, node);
    return xml;
}

} // namespace fyre::bridge
