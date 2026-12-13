#include "fyre/qt/fyre_network_monitor.h"

#include <QNetworkInformation>

namespace fyre::qt {

using fyre::bridge::ReachabilityState;

FyreNetworkMonitor::FyreNetworkMonitor(QObject* parent)
    : QObject(parent) {
    m_state.isConnected = true;
    m_state.interfaceKind = QStringLiteral("wifi");
}

void FyreNetworkMonitor::startMonitoring() {
    if (m_qtBackendAttached || m_customProvider) {
        return;
    }
    if (QNetworkInformation::loadDefaultBackend()) {
        if (QNetworkInformation* info = QNetworkInformation::instance()) {
            m_qtBackendAttached = true;
            connect(info, &QNetworkInformation::reachabilityChanged, this, [this](QNetworkInformation::Reachability) {
                updateState(readFromQtBackend());
            });
            connect(info, &QNetworkInformation::isMeteredChanged, this, [this](bool) {
                updateState(readFromQtBackend());
            });
            connect(info, &QNetworkInformation::transportMediumChanged, this, [this](QNetworkInformation::TransportMedium) {
                updateState(readFromQtBackend());
            });
            updateState(readFromQtBackend());
        }
    }
}

void FyreNetworkMonitor::setCustomProvider(ReachabilityProvider provider) {
    m_customProvider = std::move(provider);
    if (m_customProvider) {
        updateState(m_customProvider());
    }
}

void FyreNetworkMonitor::setSimulatedReachability(const ReachabilityState& state) {
    updateState(state);
}

void FyreNetworkMonitor::pollNow() {
    if (m_customProvider) {
        updateState(m_customProvider());
    } else if (m_qtBackendAttached) {
        updateState(readFromQtBackend());
    }
}

ReachabilityState FyreNetworkMonitor::readFromQtBackend() const {
    ReachabilityState st;
    const QNetworkInformation* info = QNetworkInformation::instance();
    if (info == nullptr) {
        return st;
    }
    const auto r = info->reachability();
    st.isConnected = (r != QNetworkInformation::Reachability::Disconnected);
    st.isExpensive = info->isMetered();
    st.isConstrained = false;
    switch (info->transportMedium()) {
    case QNetworkInformation::TransportMedium::Ethernet:
        st.interfaceKind = QStringLiteral("wired");
        break;
    case QNetworkInformation::TransportMedium::WiFi:
        st.interfaceKind = QStringLiteral("wifi");
        break;
    case QNetworkInformation::TransportMedium::Cellular:
        st.interfaceKind = QStringLiteral("cellular");
        break;
    case QNetworkInformation::TransportMedium::Bluetooth:
        st.interfaceKind = QStringLiteral("bluetooth");
        break;
    default:
        st.interfaceKind = QStringLiteral("other");
        break;
    }
    return st;
}

void FyreNetworkMonitor::updateState(const ReachabilityState& nextState) {
    if (m_state == nextState) {
        return;
    }
    const bool wasDisconnected = !m_state.isConnected;
    m_state = nextState;
    emit reachabilityChanged(m_state);
    if (wasDisconnected && m_state.isConnected) {
        emit reconnected();
    }
}

} // namespace fyre::qt
