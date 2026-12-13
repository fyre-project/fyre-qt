#pragma once

#include "fyre/bridge/profile.h"
#include "fyre/bridge/types.h"

#include <QHash>
#include <QMap>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QStringView>
#include <QVector>

#include <compare>
#include <functional>
#include <optional>

namespace fyre::bridge {

enum class StylesheetContentTypeStatus {
    Accepted,
    DialectMismatch,
    Unsupported,
};

[[nodiscard]] StylesheetContentTypeStatus classifyStylesheetContentType(
    QStringView contentType,
    QStringView dialect = u"qt");

[[nodiscard]] bool isSafeVssUrl(QStringView url);

class DialectCapabilities {
public:
    explicit DialectCapabilities(QString dialect = QString(kDialectName));

    [[nodiscard]] static DialectCapabilities qtDefault();

    [[nodiscard]] const QString& dialect() const { return m_dialect; }

    void registerModifier(const QString& name);
    void registerProperty(const QString& name);
    void registerFeature(const QString& name);
    void registerPseudoClass(const QString& name);
    void registerElement(const QString& name);

    [[nodiscard]] bool hasModifier(QStringView name) const;
    [[nodiscard]] bool hasProperty(QStringView name) const;
    [[nodiscard]] bool hasFeature(QStringView name) const;
    [[nodiscard]] bool hasPseudoClass(QStringView name) const;
    [[nodiscard]] bool hasElement(QStringView name) const;

    [[nodiscard]] QStringList supportedElements() const;
    [[nodiscard]] QStringList supportedModifiers() const;

    using SignatureProbe = std::function<bool(QStringView)>;
    void setSignatureProbe(SignatureProbe probe);
    [[nodiscard]] bool hasSignatureProbe() const { return static_cast<bool>(m_signatureProbe); }
    [[nodiscard]] bool probeSignature(QStringView modifierStatement) const;

    [[nodiscard]] bool evaluateSupports(QStringView query) const;

    void clearCache() const;
    [[nodiscard]] quint64 cacheHits() const { return m_cacheHits; }
    [[nodiscard]] quint64 cacheMisses() const { return m_cacheMisses; }
    [[nodiscard]] qsizetype cacheSize() const { return m_supportsCache.size(); }

private:
    bool evaluateSupportsUncached(QStringView query) const;

    QString m_dialect;
    QSet<QString> m_modifiers;
    QSet<QString> m_rawModifiers;
    QSet<QString> m_properties;
    QSet<QString> m_features;
    QSet<QString> m_pseudoClasses;
    QSet<QString> m_elements;
    SignatureProbe m_signatureProbe;

    mutable QHash<QString, bool> m_supportsCache;
    mutable quint64 m_cacheHits = 0;
    mutable quint64 m_cacheMisses = 0;
};

struct VssSpecificity {
    int ids = 0;
    int classes = 0;
    int types = 0;

    [[nodiscard]] auto operator<=>(const VssSpecificity& other) const = default;
};

struct VssStatement {
    enum class Kind {
        Modifier,
        CustomProperty,
        Reset,
    };

    Kind kind = Kind::Modifier;
    QString raw;
    QString propertyName;
    QString propertyValue;

    [[nodiscard]] static VssStatement modifier(QString statement);
    [[nodiscard]] static VssStatement customProperty(QString name, QString value);
    [[nodiscard]] static VssStatement reset();

    [[nodiscard]] bool operator==(const VssStatement& other) const = default;
};

struct VssAttrMatcher {
    enum class Op {
        Exists,
        Equals,
        Prefix,
        Suffix,
        Substring,
        Word,
        DashPrefix,
    };

    QString name;
    Op op = Op::Exists;
    QString value;

    [[nodiscard]] bool operator==(const VssAttrMatcher& other) const = default;
};

struct VssNthFormula {
    int a = 0;
    int b = 0;

    [[nodiscard]] bool matches(int oneBasedIndex) const;
    [[nodiscard]] bool operator==(const VssNthFormula& other) const = default;
};

struct VssPseudoClass {
    enum class Kind {
        Root,
        Focus,
        Hover,
        Active,
        Disabled,
        Checked,
        FirstChild,
        LastChild,
        NthChild,
    };

    Kind kind = Kind::Root;
    VssNthFormula nth;

    [[nodiscard]] bool operator==(const VssPseudoClass& other) const = default;
};

struct VssCompoundSelector {
    QString tag;
    bool universal = false;
    QStringList ids;
    QStringList classes;
    QVector<VssAttrMatcher> attributes;
    QVector<VssPseudoClass> pseudoClasses;

    [[nodiscard]] bool operator==(const VssCompoundSelector& other) const = default;
};

enum class VssCombinator {
    Descendant,
    Child,
    NextSibling,
    SubsequentSibling,
};

struct VssComplexSelector {
    QVector<VssCompoundSelector> compounds;
    QVector<VssCombinator> combinators;
    VssSpecificity specificity;
    QString rawText;

    [[nodiscard]] bool operator==(const VssComplexSelector& other) const = default;
};

struct VssRule {
    VssComplexSelector selector;
    QString layerName;
    QStringList mediaConditions;
    QStringList supportsConditions;
    QVector<VssStatement> statements;
    int sourceOrder = 0;

    [[nodiscard]] bool operator==(const VssRule& other) const = default;
};

struct VssFontFaceRule {
    FontFaceDescriptor descriptor;
    QStringList mediaConditions;
    QStringList supportsConditions;

    [[nodiscard]] bool operator==(const VssFontFaceRule& other) const = default;
};

struct VssStylesheetInput {
    QString sourceId;
    QString contentType;
    QString media;
    QString content;
};

struct VssFetchedStylesheet {
    QString contentType;
    QString content;
};

using StylesheetFetcher = std::function<std::optional<VssFetchedStylesheet>(const QString& url)>;

struct ParsedVssStylesheet {
    QStringList layerOrder;
    QVector<VssRule> rules;
    QVector<VssFontFaceRule> fontFaces;
    QVector<Diagnostic> diagnostics;
    QVector<VssStylesheetInput> rawInputs;
    QHash<QString, VssFetchedStylesheet> fetchedRegistry;
    QVector<Diagnostic> filterDiagnostics;
};

class LocalVssParser {
public:
    static constexpr int kMaxImportDepth = 8;
    static constexpr int kMaxNestingDepth = 64;

    [[nodiscard]] static QString stripCommentsAndBom(QStringView source);
    [[nodiscard]] static std::optional<VssComplexSelector> parseSelector(QStringView selectorText);
    [[nodiscard]] static QVector<VssStatement> parseInlineStyle(QStringView inlineStyle);
    [[nodiscard]] static bool evaluateMediaQuery(QStringView query, const ClientProfile& profile);

    [[nodiscard]] static ParsedVssStylesheet parse(
        QStringView source,
        const QString& sourceId = {},
        const StylesheetFetcher& fetcher = {},
        const QString& dialect = QString(kDialectName));

    [[nodiscard]] static ParsedVssStylesheet parseMultiple(
        const QVector<VssStylesheetInput>& inputs,
        const StylesheetFetcher& fetcher = {},
        const QString& dialect = QString(kDialectName));
};

struct VssEvalState {
    std::optional<NodeId> focusedNodeId;
    QSet<NodeId> hoveredNodeIds;
    QSet<NodeId> activeNodeIds;
};

struct VssEngineResult {
    QHash<NodeId, QStringList> resolvedModifiersByNode;
    QHash<NodeId, QMap<QString, QString>> customPropertiesByNode;
    QStringList styleTable;
    QVector<RenderOp> styleOps;
    QVector<FontFaceDescriptor> activeFontFaces;
    QVector<Diagnostic> diagnostics;
};

class LocalVssEngine {
public:
    static constexpr int kMaxVarExpansionDepth = 16;
    static constexpr qsizetype kMaxVarExpansionBytes = 4096;
    static constexpr int kMaxVarExpansionSteps = 256;

    explicit LocalVssEngine(DialectCapabilities capabilities = DialectCapabilities::qtDefault());

    [[nodiscard]] const DialectCapabilities& capabilities() const { return m_capabilities; }
    [[nodiscard]] DialectCapabilities& capabilities() { return m_capabilities; }

    [[nodiscard]] VssEngineResult evaluate(
        const SubtreeNode& root,
        const ParsedVssStylesheet& stylesheet,
        const ClientProfile& profile,
        const VssEvalState& state = {},
        const QHash<NodeId, QStringList>* previousModifiers = nullptr) const;

    [[nodiscard]] VssEngineResult evaluateSources(
        const SubtreeNode& root,
        const QVector<VssStylesheetInput>& inputs,
        const ClientProfile& profile,
        const StylesheetFetcher& fetcher = {},
        const VssEvalState& state = {},
        const QHash<NodeId, QStringList>* previousModifiers = nullptr) const;

private:
    DialectCapabilities m_capabilities;
};

} // namespace fyre::bridge
