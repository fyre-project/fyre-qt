#pragma once

#include "fyre/qt/fyre_capabilities.h"

#include <QString>

#include <functional>
#include <optional>

namespace fyre::location {

struct LocationCoordinate {
    double latitude = 0.0;
    double longitude = 0.0;
    double altitude = 0.0;
    double horizontalAccuracy = 0.0;
    qint64 timestampMs = 0;
};

class LocationProvider {
public:
    virtual ~LocationProvider() = default;
    [[nodiscard]] virtual QString authorizationStatus() const = 0;
    [[nodiscard]] virtual bool requestPermission() = 0;
    [[nodiscard]] virtual std::optional<LocationCoordinate> currentPosition() = 0;
};

class QtLocationCapability final : public fyre::qt::FyreCapabilityProvider {
public:
    QtLocationCapability();
    explicit QtLocationCapability(std::shared_ptr<LocationProvider> provider);
    ~QtLocationCapability() override = default;

    [[nodiscard]] QString capabilityId() const override { return QStringLiteral("fyre.location"); }
    [[nodiscard]] QJsonObject invoke(const QString& method, const QJsonObject& payload) override;

    [[nodiscard]] static bool hasQtPositioningBackend();

private:
    std::shared_ptr<LocationProvider> m_provider;
};

} // namespace fyre::location
