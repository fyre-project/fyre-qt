#pragma once

#include "fyre/qt/fyre_qt_types.h"

#include <QObject>
#include <QString>

#include <functional>

namespace fyre::qt {

class FyreNetworkMonitor : public QObject {
    Q_OBJECT

    Q_PROPERTY(bool isConnected READ isConnected NOTIFY reachabilityChanged)
    Q_PROPERTY(bool isExpensive READ isExpensive NOTIFY reachabilityChanged)
    Q_PROPERTY(bool isConstrained READ isConstrained NOTIFY reachabilityChanged)
    Q_PROPERTY(QString interfaceKind READ interfaceKind NOTIFY reachabilityChanged)

public:
    using ReachabilityProvider = std::function<fyre::bridge::ReachabilityState()>;

    explicit FyreNetworkMonitor(QObject* parent = nullptr);
    ~FyreNetworkMonitor() override = default;

    void startMonitoring();
    void setCustomProvider(ReachabilityProvider provider);
    void setSimulatedReachability(const fyre::bridge::ReachabilityState& state);
    void pollNow();

    [[nodiscard]] fyre::bridge::ReachabilityState currentState() const { return m_state; }
    [[nodiscard]] bool isConnected() const { return m_state.isConnected; }
    [[nodiscard]] bool isExpensive() const { return m_state.isExpensive; }
    [[nodiscard]] bool isConstrained() const { return m_state.isConstrained; }
    [[nodiscard]] QString interfaceKind() const { return toQString(m_state.interfaceKind); }

signals:
    void reachabilityChanged(const fyre::bridge::ReachabilityState& state);
    void reconnected();

private:
    void updateState(const fyre::bridge::ReachabilityState& nextState);
    [[nodiscard]] fyre::bridge::ReachabilityState readFromQtBackend() const;

    fyre::bridge::ReachabilityState m_state;
    ReachabilityProvider m_customProvider;
    bool m_qtBackendAttached = false;
};

} // namespace fyre::qt
