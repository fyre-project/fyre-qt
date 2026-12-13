#include "fyre/bridge/vml_parser.h"

#include "crane_wire_codec.h"

#include <QRegularExpression>

#include <algorithm>

namespace fyre::bridge {

namespace {

bool startsWithCaseInsensitive(QStringView haystack, qsizetype offset, QLatin1StringView needle) {
    if (offset < 0 || offset + needle.size() > haystack.size()) {
        return false;
    }
    return haystack.mid(offset, needle.size()).compare(needle, Qt::CaseInsensitive) == 0;
}

std::optional<QString> wireAttr(const detail::WireSubtreeNode& node, QLatin1StringView name) {
    for (const auto& kv : node.attributes) {
        if (kv.key == name) {
            return kv.value;
        }
    }
    return std::nullopt;
}

QString collectDirectText(const detail::WireSubtreeNode& node) {
    QString out;
    for (const auto& child : node.children) {
        if (child.kind == detail::WireNodeKind::Text) {
            out.append(child.textValue);
        }
    }
    return out;
}

void renumberSubtreeIds(SubtreeNode& node, NodeId& cursor) {
    node.id = cursor++;
    for (auto& child : node.children) {
        renumberSubtreeIds(child, cursor);
    }
}

void collectWireResolvedStyles(
    const detail::WireSubtreeNode& wireNode,
    QHash<NodeId, QStringList>& outStyles) {
    if (wireNode.kind == detail::WireNodeKind::Element) {
        QStringList stmts;
        if (wireNode.resolvedStyleStatements.has_value()) {
            stmts = *wireNode.resolvedStyleStatements;
        }
        outStyles.insert(static_cast<NodeId>(wireNode.id), std::move(stmts));
    }
    for (const auto& child : wireNode.children) {
        if (child.kind == detail::WireNodeKind::Element
            || child.kind == detail::WireNodeKind::DocumentFragment
            || child.kind == detail::WireNodeKind::Document) {
            collectWireResolvedStyles(child, outStyles);
        }
    }
}

void extractHeadMetadata(
    const detail::WireSubtreeNode& headNode,
    VmlHeadMetadata& head,
    QVector<Diagnostic>& diagnostics) {
    for (const auto& child : headNode.children) {
        const bool isElement = (child.kind == detail::WireNodeKind::Element);
        const bool isTemplate = (child.kind == detail::WireNodeKind::Template)
            || (isElement && child.tagName == QLatin1StringView("template"));
        if (!isElement && !isTemplate) {
            continue;
        }

        if (isTemplate) {
            const QString nameAttr = wireAttr(child, QLatin1StringView("name")).value_or(QString{});
            const QString presAttr = wireAttr(child, QLatin1StringView("presentation")).value_or(QString{});
            const auto kind = lifecycleTemplateKindFromString(nameAttr);

            if (!kind.has_value()) {
                diagnostics.append(Diagnostic{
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
                    diagnostics.append(Diagnostic{
                        DiagnosticSeverity::Warning,
                        QStringLiteral("VML_UNKNOWN_LIFECYCLE_PRESENTATION"),
                        QStringLiteral("Unknown lifecycle presentation '%1'; defaulting to 'automatic'.")
                            .arg(presAttr),
                        std::nullopt,
                    });
                }
            }

            const SubtreeNode convertedWrapper = detail::fromWireSubtreeNode(child, false);
            QVector<SubtreeNode> children = convertedWrapper.children;
            NodeId localNextId = 1;
            for (auto& tmplChild : children) {
                renumberSubtreeIds(tmplChild, localNextId);
            }

            if (children.size() == 1) {
                tmpl.parsedRoot = children.first();
                tmpl.vmlMarkup = VmlParser::serializeSubtreeToXml(*tmpl.parsedRoot);
            } else if (!children.isEmpty()) {
                SubtreeNode frag;
                frag.id = localNextId++;
                frag.kind = NodeKind::Fragment;
                frag.children = std::move(children);
                tmpl.vmlMarkup = VmlParser::serializeSubtreeToXml(frag);
                tmpl.parsedRoot = std::move(frag);
            }

            head.lifecycleTemplates.append(std::move(tmpl));
            continue;
        }

        const QString& tag = child.tagName;
        if (tag == QLatin1StringView("title")) {
            head.title = collectDirectText(child).trimmed();
        } else if (tag == QLatin1StringView("link")) {
            VmlStylesheetLink link;
            link.rel = wireAttr(child, QLatin1StringView("rel")).value_or(QString{});
            link.type = wireAttr(child, QLatin1StringView("type")).value_or(QString{});
            link.href = wireAttr(child, QLatin1StringView("href")).value_or(QString{});
            link.media = wireAttr(child, QLatin1StringView("media")).value_or(QString{});
            head.links.append(link);
            if (link.isStylesheet()) {
                head.styleSources.append(VmlStyleSource{link});
            }
        } else if (tag == QLatin1StringView("style")) {
            VmlInlineStyle style;
            style.type = wireAttr(child, QLatin1StringView("type")).value_or(QString{});
            style.media = wireAttr(child, QLatin1StringView("media")).value_or(QString{});
            style.content = collectDirectText(child);
            head.inlineStyles.append(style);
            head.styleSources.append(VmlStyleSource{style});
        } else if (tag == QLatin1StringView("meta")) {
            const QString name = wireAttr(child, QLatin1StringView("name")).value_or(QString{});
            const QString content = wireAttr(child, QLatin1StringView("content")).value_or(QString{});
            if (!name.isEmpty()) {
                head.meta.insert(name, content);
            }
        } else if (tag == QLatin1StringView("FontFace")) {
            FontFaceDescriptor ff;
            ff.family = wireAttr(child, QLatin1StringView("family")).value_or(QString{});
            ff.src = wireAttr(child, QLatin1StringView("src")).value_or(QString{});
            ff.weight = wireAttr(child, QLatin1StringView("weight")).value_or(QString{});
            ff.style = wireAttr(child, QLatin1StringView("style")).value_or(QString{});
            ff.display = wireAttr(child, QLatin1StringView("display")).value_or(QString{});
            head.fontFaces.append(std::move(ff));
        }
    }
}

} // namespace

namespace detail {

bool validateQtVmlDoctypeProlog(
    QStringView rawInput,
    QString& outDoctype,
    QVector<Diagnostic>& outDiagnostics) {
    outDoctype.clear();
    qsizetype i = 0;
    const qsizetype len = rawInput.size();
    if (len > 0 && rawInput[0] == QChar(0xFEFF)) {
        i = 1;
    }

    while (i < len) {
        const qsizetype lt = rawInput.indexOf(u'<', i);
        if (lt < 0 || lt + 1 >= len) {
            break;
        }
        if (startsWithCaseInsensitive(rawInput, lt, QLatin1StringView("<!--"))) {
            const qsizetype endComment = rawInput.indexOf(QLatin1StringView("-->"), lt + 4);
            if (endComment < 0) {
                break; // Let crane-mock emit parse error.
            }
            i = endComment + 3;
            continue;
        }
        if (rawInput[lt + 1] == u'?') {
            const qsizetype endPi = rawInput.indexOf(QLatin1StringView("?>"), lt + 2);
            if (endPi < 0) {
                break;
            }
            i = endPi + 2;
            continue;
        }
        if (startsWithCaseInsensitive(rawInput, lt, QLatin1StringView("<!DOCTYPE"))) {
            const qsizetype pos = lt + 9;
            if (pos >= len || !rawInput[pos].isSpace()) {
                return true; // Let crane-mock reject malformed/unsafe DOCTYPE.
            }
            qsizetype gt = -1;
            for (qsizetype p = pos; p < len; ++p) {
                const QChar ch = rawInput[p];
                if (ch == u'[' || ch == u'"' || ch == u'\'') {
                    return true; // Let crane-mock reject DTD subset / external identifiers.
                }
                if (ch == u'>') {
                    gt = p;
                    break;
                }
            }
            if (gt < 0) {
                return true;
            }
            static const QRegularExpression kWhitespace(QStringLiteral("\\s+"));
            const QString body = rawInput.mid(pos, gt - pos).trimmed().toString();
            const QStringList tokens = body.split(kWhitespace, Qt::SkipEmptyParts);
            if (tokens.size() == 1) {
                const QString lowered = tokens.first().toLower();
                if (lowered == QLatin1StringView("qt+vml") || lowered == QLatin1StringView("vml")) {
                    if (outDoctype.isEmpty()) {
                        outDoctype = lowered;
                    }
                    // Continue scanning so duplicate DOCTYPE or trailing DTD declarations
                    // are still passed to crane-mock's strict security scanner.
                } else {
                    outDiagnostics.append(Diagnostic{
                        DiagnosticSeverity::Error,
                        QStringLiteral("VML_SECURITY_ERROR"),
                        QStringLiteral("Unsupported VML doctype '%1'; expected 'qt+vml' or 'vml'.")
                            .arg(tokens.first()),
                        std::nullopt,
                    });
                    return false;
                }
            }
            i = gt + 1;
            continue;
        }
        if (rawInput[lt + 1] == u'!') {
            return true; // Let crane-mock reject <!ENTITY/<!ATTLIST/etc.
        }
        // First element reached: stop prolog scan.
        break;
    }

    return true;
}

bool extractVmlDocumentFromWire(
    const WireSubtreeNode& wireDoc,
    NodeId nextNodeId,
    const QString& doctype,
    ParsedVmlDocument& outDocument,
    QVector<Diagnostic>& outDiagnostics,
    QHash<NodeId, QStringList>* outResolvedStyles) {
    const WireSubtreeNode* rootElement = nullptr;
    if (wireDoc.kind == WireNodeKind::Document) {
        for (const auto& child : wireDoc.children) {
            if (child.kind == WireNodeKind::Element) {
                rootElement = &child;
                break;
            }
        }
    } else if (wireDoc.kind == WireNodeKind::Element) {
        rootElement = &wireDoc;
    }

    if (rootElement == nullptr) {
        outDiagnostics.append(Diagnostic{
            DiagnosticSeverity::Error,
            QStringLiteral("VML_PARSE_ERROR"),
            QStringLiteral("No root element found in VML input."),
            std::nullopt,
        });
        return false;
    }

    ParsedVmlDocument doc;
    doc.doctype = doctype;
    NodeId maxNextId = nextNodeId == kInvalidNodeId ? 1 : nextNodeId;

    if (rootElement->tagName == QLatin1StringView("vml")) {
        doc.isFragment = false;
        const WireSubtreeNode* bodyWire = nullptr;
        QVector<const WireSubtreeNode*> directWires;

        for (const auto& section : rootElement->children) {
            if (section.kind != WireNodeKind::Element) {
                continue;
            }
            if (section.tagName == QLatin1StringView("head")) {
                extractHeadMetadata(section, doc.head, outDiagnostics);
            } else if (section.tagName == QLatin1StringView("body")) {
                bodyWire = &section;
            } else {
                directWires.append(&section);
            }
        }

        if (bodyWire != nullptr) {
            doc.root = fromWireSubtreeNode(*bodyWire, false);
            if (outResolvedStyles != nullptr) {
                collectWireResolvedStyles(*bodyWire, *outResolvedStyles);
            }
        } else if (directWires.size() == 1) {
            doc.root = fromWireSubtreeNode(*directWires.first(), false);
            if (outResolvedStyles != nullptr) {
                collectWireResolvedStyles(*directWires.first(), *outResolvedStyles);
            }
        } else {
            SubtreeNode body;
            body.id = maxNextId++;
            body.kind = directWires.isEmpty() ? NodeKind::Element : NodeKind::Fragment;
            if (directWires.isEmpty()) {
                body.tag = QStringLiteral("body");
            }
            for (const WireSubtreeNode* direct : directWires) {
                body.children.append(fromWireSubtreeNode(*direct, false));
                if (outResolvedStyles != nullptr) {
                    collectWireResolvedStyles(*direct, *outResolvedStyles);
                }
            }
            doc.root = std::move(body);
        }
    } else {
        doc.isFragment = true;
        doc.root = fromWireSubtreeNode(*rootElement, false);
        if (outResolvedStyles != nullptr) {
            collectWireResolvedStyles(*rootElement, *outResolvedStyles);
        }
    }

    doc.nextNodeId = std::max<NodeId>(maxNextId, doc.root.id + 1);
    outDocument = std::move(doc);
    return true;
}

} // namespace detail

bool VmlStylesheetLink::isStylesheet() const {
    static const QRegularExpression kWhitespace(QStringLiteral("\\s+"));
    const QStringList relTokens = rel.trimmed().toLower().split(kWhitespace, Qt::SkipEmptyParts);
    return relTokens.contains(QStringLiteral("stylesheet"));
}

VmlParseResult VmlParser::parse(QStringView vmlSource, NodeId startNodeId) {
    VmlParseResult result;

    if (vmlSource.trimmed().isEmpty()) {
        result.diagnostics.append(Diagnostic{
            DiagnosticSeverity::Error,
            QStringLiteral("VML_PARSE_ERROR"),
            QStringLiteral("VML input is empty."),
            std::nullopt,
        });
        return result;
    }

    QString doctype;
    if (!detail::validateQtVmlDoctypeProlog(vmlSource, doctype, result.diagnostics)) {
        return result;
    }

    const QByteArray utf8 = vmlSource.toUtf8();
    crane_node_id nextId = (startNodeId == kInvalidNodeId) ? 1 : static_cast<crane_node_id>(startNodeId);
    detail::OwnedCraneBytes wireOut;
    detail::OwnedCraneBytes errOut;
    uint32_t errLine = 0;
    uint32_t errCol = 0;

    const crane_mock_status status = crane_vml_parse_ex(
        detail::asCraneBytes(utf8),
        &nextId,
        /*extract_envelope=*/false,
        wireOut.outPtr(),
        errOut.outPtr(),
        &errLine,
        &errCol);

    if (status != CRANE_MOCK_OK) {
        const QString errMsg = errOut.toQString();
        const bool isSecurity = errMsg.contains(QLatin1StringView("security violation"), Qt::CaseInsensitive);
        result.diagnostics.append(Diagnostic{
            DiagnosticSeverity::Error,
            isSecurity ? QStringLiteral("VML_SECURITY_ERROR") : QStringLiteral("VML_PARSE_ERROR"),
            errMsg.isEmpty()
                ? QStringLiteral("VML parse error at line %1, column %2.").arg(errLine).arg(errCol)
                : errMsg,
            std::nullopt,
        });
        return result;
    }

    detail::WireDecoder dec(wireOut.view());
    detail::WireSubtreeNode wireDoc;
    if (!dec.readSubtreeNode(wireDoc)) {
        result.diagnostics.append(Diagnostic{
            DiagnosticSeverity::Error,
            QStringLiteral("VML_PARSE_ERROR"),
            QStringLiteral("Failed to decode parsed VML wire subtree."),
            std::nullopt,
        });
        return result;
    }

    ParsedVmlDocument doc;
    if (!detail::extractVmlDocumentFromWire(
            wireDoc,
            static_cast<NodeId>(nextId),
            doctype,
            doc,
            result.diagnostics)) {
        return result;
    }

    result.ok = true;
    result.document = std::move(doc);
    return result;
}

QString VmlParser::serializeSubtreeToXml(const SubtreeNode& node) {
    detail::WireEncoder enc;
    enc.writeSubtreeNode(detail::toWireSubtreeNode(node));

    detail::OwnedCraneBytes outVml;
    const crane_mock_status status = crane_vml_serialize(enc.view(), outVml.outPtr());
    if (status != CRANE_MOCK_OK) {
        return {};
    }
    return outVml.toQString();
}

} // namespace fyre::bridge
