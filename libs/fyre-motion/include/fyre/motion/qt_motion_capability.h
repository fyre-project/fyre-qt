#pragma once

#include "fyre/qt/fyre_capabilities.h"

#include <optional>

namespace fyre::motion {

struct MotionReading {
    double x = 0.0;
    double y = 0.0;
    double z = 0.0;
    qint64 timestampMs = 0;
};

class MotionProvider {
public:
    virtual ~MotionProvider() = default;
    [[nodiscard]] virtual bool isAvailable() const = 0;
    [[nodiscard]] virtual std::optional<MotionReading> accelerometerReading() = 0;
    [[nodiscard]] virtual std::optional<MotionReading> gyroscopeReading() = 0;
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
