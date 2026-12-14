#pragma once

#include "fyre/qt/fyre_capabilities.h"

#include <memory>
#include <optional>

namespace fyre::motion {

struct AccelerationSample {
    double x = 0.0;
    double y = 0.0;
    double z = 0.0;
};

struct RotationRateSample {
    double alpha = 0.0;
    double beta = 0.0;
    double gamma = 0.0;
};

struct MotionSnapshot {
    AccelerationSample acceleration;
    RotationRateSample rotationRate;
    double timestamp = 0.0;
};

class MotionProvider {
public:
    virtual ~MotionProvider() = default;
    [[nodiscard]] virtual bool isAvailable() const = 0;
    [[nodiscard]] virtual bool isPermissionDenied() const { return false; }
    [[nodiscard]] virtual std::optional<MotionSnapshot> currentMotion() = 0;
};

class QtMotionCapability final : public fyre::qt::FyreCapabilityProvider {
public:
    QtMotionCapability();
    explicit QtMotionCapability(std::shared_ptr<MotionProvider> provider);
    ~QtMotionCapability() override = default;

    [[nodiscard]] QString capabilityId() const override { return QStringLiteral("fyre.motion"); }
    [[nodiscard]] QJsonObject invoke(const QString& method, const QJsonObject& payload) override;

    [[nodiscard]] static bool hasQtSensorsBackend();

private:
    std::shared_ptr<MotionProvider> m_provider;
};

} // namespace fyre::motion
