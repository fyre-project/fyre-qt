#pragma once

#include "fyre/qt/fyre_capabilities.h"

#include <QString>

#include <memory>
#include <optional>

namespace fyre::location {

struct LocationCoordinate {
    double latitude = 0.0;
    double longitude = 0.0;
    double accuracy = 0.0;
    double timestamp = 0.0;
};

class LocationProvider {
public:
    virtual ~LocationProvider() = default;
    // Returns "granted", "denied", or "unavailable".
    [[nodiscard]] virtual QString authorizationStatus() const = 0;
    [[nodiscard]] virtual std::optional<LocationCoordinate> currentPosition(
        bool enableHighAccuracy,
        double timeoutMs) = 0;
};

class QtGeolocationCapability final : public fyre::qt::FyreCapabilityProvider {
public:
    QtGeolocationCapability();
    explicit QtGeolocationCapability(std::shared_ptr<LocationProvider> provider);
    ~QtGeolocationCapability() override = default;

    [[nodiscard]] QString capabilityId() const override { return QStringLiteral("fyre.geolocation"); }
    [[nodiscard]] QJsonObject invoke(const QString& method, const QJsonObject& payload) override;

    [[nodiscard]] static bool hasQtPositioningBackend();

private:
    std::shared_ptr<LocationProvider> m_provider;
};

// Backwards-compatible C++ type alias (capabilityId() is strictly canonical "fyre.geolocation").
using QtLocationCapability = QtGeolocationCapability;

} // namespace fyre::location
