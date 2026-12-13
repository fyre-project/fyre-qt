#pragma once

#include "fyre/bridge/mock_host.h"
#include "fyre/bridge/profile.h"
#include "fyre/bridge/types.h"
#include "fyre/qt/fyre_font_registry.h"
#include "fyre/qt/fyre_store.h"
#include "fyre/qt/fyre_theme.h"

#include <QObject>
#include <QPointer>
#include <QQmlEngine>
#include <QString>
#include <QVariant>
#include <QVariantList>
#include <QVariantMap>

#include <functional>
#include <memory>

namespace fyre::qt {

void initFyreQtResources();

class FyreTabSession : public QObject {
    Q_OBJECT

    Q_PROPERTY(qulonglong tabId READ tabId CONSTANT)
    Q_PROPERTY(qulonglong rootNodeId READ rootNodeId NOTIFY stateChanged)
    Q_PROPERTY(quint64 rootGeneration READ rootGeneration NOTIFY stateChanged)
    Q_PROPERTY(quint64 dataVersion READ dataVersion NOTIFY stateChanged)
    Q_PROPERTY(QVariantMap rootNodeVariant READ rootNodeVariant NOTIFY stateChanged)
    Q_PROPERTY(int nodeCount READ nodeCount NOTIFY stateChanged)
    Q_PROPERTY(int diagnosticCount READ diagnosticCount NOTIFY stateChanged)
    Q_PROPERTY(QVariantList diagnosticsVariant READ diagnosticsVariant NOTIFY stateChanged)
    Q_PROPERTY(quint64 revision READ revision NOTIFY stateChanged)
    Q_PROPERTY(QString pageTitle READ pageTitle NOTIFY stateChanged)
    Q_PROPERTY(QString currentUrl READ currentUrl NOTIFY navigationStateChanged)
    Q_PROPERTY(int historyDepth READ historyDepth NOTIFY navigationStateChanged)
    Q_PROPERTY(bool canGoBack READ canGoBack NOTIFY navigationStateChanged)
    Q_PROPERTY(bool canGoForward READ canGoForward NOTIFY navigationStateChanged)
    Q_PROPERTY(QString connectionState READ connectionState NOTIFY connectionStateChanged)
    Q_PROPERTY(QVariantMap activeDialog READ activeDialog NOTIFY activeDialogChanged)
    Q_PROPERTY(QVariantMap lifecycleTemplateVariant READ lifecycleTemplateVariant NOTIFY lifecycleChanged)
    Q_PROPERTY(double lastCommitMs READ lastCommitMs NOTIFY stateChanged)

public:
    explicit FyreTabSession(
        fyre::bridge::LocalVmlMockHost* host,
        fyre::bridge::TabId tabId,
        FyreFontRegistry* fontRegistry,
        QObject* parent = nullptr);
    ~FyreTabSession() override;

    [[nodiscard]] qulonglong tabId() const { return static_cast<qulonglong>(m_tabId); }
    [[nodiscard]] qulonglong rootNodeId() const;
    [[nodiscard]] quint64 rootGeneration() const { return m_rootGeneration; }
    [[nodiscard]] quint64 dataVersion() const { return m_dataVersion; }
    [[nodiscard]] QVariantMap rootNodeVariant() const { return m_rootNodeVariant; }
    [[nodiscard]] int nodeCount() const { return m_store.nodeCount(); }
    [[nodiscard]] int diagnosticCount() const { return static_cast<int>(m_store.diagnostics().size()); }
    [[nodiscard]] QVariantList diagnosticsVariant() const;
    [[nodiscard]] quint64 revision() const { return m_store.revision(); }
    [[nodiscard]] QString pageTitle() const { return m_store.title(); }
    [[nodiscard]] QString currentUrl() const;
    [[nodiscard]] int historyDepth() const;
    [[nodiscard]] bool canGoBack() const;
    [[nodiscard]] bool canGoForward() const;
    [[nodiscard]] QString connectionState() const;
    [[nodiscard]] QVariantMap activeDialog() const { return m_activeDialog; }
    [[nodiscard]] QVariantMap lifecycleTemplateVariant() const { return m_lifecycleTemplateVariant; }
    [[nodiscard]] double lastCommitMs() const { return m_lastCommitMs; }

    [[nodiscard]] FyreStore& store() { return m_store; }
    [[nodiscard]] const FyreStore& store() const { return m_store; }
    [[nodiscard]] FyreFontRegistry* fontRegistry() const { return m_fontRegistry; }

    void setLifecycleActionHandler(std::function<void(const QString&)> handler);
    void applyCommit(const fyre::bridge::RenderCommit& commit);
    void refreshFromStore();

    Q_INVOKABLE QVariantMap nodeVariant(qulonglong nodeId) const;
    Q_INVOKABLE QVariantList childIds(qulonglong nodeId) const;
    Q_INVOKABLE void activate(qulonglong nodeId);
    Q_INVOKABLE void editControl(qulonglong nodeId, const QString& kind, const QVariant& value);
    Q_INVOKABLE void dispatchCustomEvent(
        qulonglong nodeId,
        const QString& name,
        const QVariantMap& payload = {});
    Q_INVOKABLE void setFocus(qulonglong nodeId, bool focused);
    Q_INVOKABLE void setHover(qulonglong nodeId, bool hovered);
    Q_INVOKABLE void respondDialog(bool accepted, const QString& text = {});
    Q_INVOKABLE void triggerLifecycleAction(const QString& action);
    Q_INVOKABLE void navigate(const QString& path);
    Q_INVOKABLE void goBack();
    Q_INVOKABLE void goForward();
    Q_INVOKABLE void reload();
    Q_INVOKABLE void popToRoot();

signals:
    void stateChanged();
    void navigationStateChanged();
    void connectionStateChanged();
    void activeDialogChanged();
    void lifecycleChanged();
    void lifecycleActionTriggered(const QString& action);

private:
    void handleHostCommit(const fyre::bridge::RenderCommit& commit);
    void handleHostNavigation(const fyre::bridge::NavigationEvent& event);
    void handleHostDialogRequest(const fyre::bridge::DialogRequest& request);
    void handleHostDialogResponse(const fyre::bridge::DialogResponse& response);
    void handleHostConnectionState(fyre::bridge::ConnectionState state);
    void rebuildCachedRootVariant();
    void updateActiveDialogFromHost();
    void updateLifecycleOverlay(const fyre::bridge::NavigationEvent& event);

    QPointer<fyre::bridge::LocalVmlMockHost> m_host;
    fyre::bridge::TabId m_tabId = fyre::bridge::kInvalidTabId;
    FyreFontRegistry* m_fontRegistry = nullptr;
    FyreStore m_store;
    LifecycleContext m_lifecycleContext;

    quint64 m_rootGeneration = 0;
    quint64 m_dataVersion = 0;
    double m_lastCommitMs = 0.0;
    QVariantMap m_rootNodeVariant;
    QVariantMap m_activeDialog;
    QVariantMap m_lifecycleTemplateVariant;
    std::function<void(const QString&)> m_lifecycleActionHandler;

    quint64 m_commitListenerToken = 0;
    quint64 m_navListenerToken = 0;
    quint64 m_dialogReqListenerToken = 0;
    quint64 m_dialogRespListenerToken = 0;
    quint64 m_connListenerToken = 0;
};

class FyreEngine : public QObject {
    Q_OBJECT

    Q_PROPERTY(FyreTabSession* activeSession READ activeSession NOTIFY activeSessionChanged)
    Q_PROPERTY(QString themeId READ themeId NOTIFY themeChanged)
    Q_PROPERTY(QVariantMap theme READ theme NOTIFY themeChanged)
    Q_PROPERTY(QVariantList availableThemes READ availableThemes CONSTANT)
    Q_PROPERTY(QString acceptHeader READ acceptHeader NOTIFY profileChanged)

public:
    explicit FyreEngine(
        fyre::bridge::LocalVmlMockHost* externalHost = nullptr,
        QObject* parent = nullptr);
    ~FyreEngine() override;

    [[nodiscard]] fyre::bridge::LocalVmlMockHost* host() const { return m_host; }
    [[nodiscard]] FyreFontRegistry& fontRegistry() { return m_fontRegistry; }
    [[nodiscard]] const FyreFontRegistry& fontRegistry() const { return m_fontRegistry; }

    [[nodiscard]] FyreTabSession* activeSession() const { return m_activeSession; }
    [[nodiscard]] QString themeId() const { return fyre::bridge::toWireString(m_theme); }
    [[nodiscard]] QVariantMap theme() const { return paletteForTheme(m_theme).toVariantMap(); }
    [[nodiscard]] QVariantList availableThemes() const { return allOmarchyPalettesVariant(); }
    [[nodiscard]] QString acceptHeader() const;

    Q_INVOKABLE FyreTabSession* createSession(const QString& initialPath = {});
    Q_INVOKABLE void setTheme(const QString& themeId);
    void setClientProfile(const fyre::bridge::ClientProfile& profile);

    static void registerQmlImageProvider(QQmlEngine* qmlEngine);

signals:
    void activeSessionChanged();
    void themeChanged();
    void profileChanged();

private:
    std::unique_ptr<fyre::bridge::LocalVmlMockHost> m_ownedHost;
    QPointer<fyre::bridge::LocalVmlMockHost> m_host;
    FyreFontRegistry m_fontRegistry;
    FyreTabSession* m_activeSession = nullptr;
    fyre::bridge::OmarchyTheme m_theme = fyre::bridge::OmarchyTheme::TokyoNight;
};

} // namespace fyre::qt
