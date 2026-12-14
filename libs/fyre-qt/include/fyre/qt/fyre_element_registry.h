#pragma once

#include "fyre/qt/fyre_qt_types.h"
#include "fyre/qt/fyre_style_parser.h"

#include <QHash>
#include <QMutex>
#include <QString>
#include <QStringList>
#include <QStringView>
#include <QUrl>
#include <QVector>

#include <functional>
#include <optional>

namespace fyre::qt {

struct ElementDescriptor {
    QString tagName;
    QUrl qmlUrl;
    QString builtInKind;
    bool isBlockElement = false;
    bool isTextWrapping = false;
    bool isEnvelopeTag = false;
    ElementModifierCategory modifierCategory = ElementModifierCategory::Generic;
    fyre::bridge::ElementDefinitionSpec spec;
};

class FyreElementRegistry {
public:
    using NativeFunctionHandler = std::function<QString(
        fyre::bridge::TabId tabId,
        fyre::bridge::NodeId nodeId,
        const QString& argumentJson)>;
    using ChangeListener = std::function<void()>;

    FyreElementRegistry();

    static FyreElementRegistry& shared();

    // Validates that a QML component URL is a safe bundled qrc: resource (NEVER remote http(s): or file:).
    [[nodiscard]] static bool isAllowedQmlComponentUrl(const QUrl& qmlUrl);

    // Dynamic custom view registration (strictly qrc: URLs, rejects reserved lowercase envelope tags).
    bool registerView(
        const QString& tagName,
        const QUrl& qmlUrl,
        fyre::bridge::ElementDefinitionSpec spec = {},
        bool isBlockElement = false);
    bool unregisterView(const QString& tagName);

    // Dynamic native function registration (wired to EngineHost::setNativeFunctionHook)
    bool registerFunction(const QString& name, NativeFunctionHandler handler);
    bool unregisterFunction(const QString& name);
    [[nodiscard]] bool hasFunction(QStringView name) const;
    [[nodiscard]] QStringList registeredFunctionNames() const;
    [[nodiscard]] QString invokeFunction(
        fyre::bridge::TabId tabId,
        fyre::bridge::NodeId nodeId,
        const QString& name,
        const QString& argumentJson) const;

    // Public custom modifier registration (proxies to FyreQtStyleParser & notifies hosts)
    void registerModifier(
        const QString& name,
        FyreQtStyleParser::CustomModifierHandler handler,
        ModifierContext context = ModifierContext::View);
    bool unregisterModifier(const QString& name);

    // Lookup & tag canonicalization
    [[nodiscard]] bool isKnownTag(QStringView tag) const;
    [[nodiscard]] std::optional<ElementDescriptor> lookup(QStringView tag) const;
    [[nodiscard]] QString resolveCanonicalTag(
        QStringView tag,
        bool* wasCasingTypo = nullptr,
        bool* wasUnknown = nullptr) const;
    [[nodiscard]] QStringList registeredTagNames(bool includeEnvelopeTags = false) const;

    // Boot-time / dynamic DialectManifest & DialectCapabilities builders
    [[nodiscard]] fyre::bridge::DialectManifest makeDialectManifest(
        const QStringList& capabilityIds = {}) const;
    [[nodiscard]] fyre::bridge::DialectCapabilities makeDialectCapabilities() const;

    quint64 addChangeListener(ChangeListener listener);
    void removeChangeListener(quint64 token);

private:
    void registerBuiltIns();
    void registerBuiltIn(
        const QString& tagName,
        const QString& builtInKind,
        bool isBlockElement,
        bool isTextWrapping,
        ElementModifierCategory modifierCategory,
        fyre::bridge::ElementDefinitionSpec spec,
        bool isEnvelopeTag = false);
    void notifyChanged();

    mutable QMutex m_mutex;
    QHash<QString, ElementDescriptor> m_elementsByExactTag;
    QHash<QString, QString> m_lowerToCanonicalTag;
    QHash<QString, NativeFunctionHandler> m_functions;
    QHash<quint64, ChangeListener> m_changeListeners;
    quint64 m_nextListenerToken = 1;
};

} // namespace fyre::qt
