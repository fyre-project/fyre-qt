#include "fyre/motion/qt_motion_capability.h"

#include <QDateTime>

#include <cmath>

#ifdef FYRE_HAS_QT_SENSORS
#include <QAccelerometer>
#include <QGyroscope>
#endif

namespace fyre::motion {

namespace {

bool isValidMotionSnapshot(const MotionSnapshot& s) {
    return std::isfinite(s.acceleration.x)
        && std::isfinite(s.acceleration.y)
        && std::isfinite(s.acceleration.z)
        && std::isfinite(s.rotationRate.alpha)
        && std::isfinite(s.rotationRate.beta)
        && std::isfinite(s.rotationRate.gamma)
        && std::isfinite(s.timestamp);
}

class DefaultQtMotionProvider final : public MotionProvider {
public:
    bool isAvailable() const override {
#ifdef FYRE_HAS_QT_SENSORS
        QAccelerometer accel;
        return accel.connectToBackend();
#else
        return false;
#endif
    }

    std::optional<MotionSnapshot> currentMotion() override {
#ifdef FYRE_HAS_QT_SENSORS
        QAccelerometer accel;
        QGyroscope gyro;
        const bool hasAccel = accel.connectToBackend() && accel.start();
        const bool hasGyro = gyro.connectToBackend() && gyro.start();
        if (!hasAccel && !hasGyro) {
            return std::nullopt;
        }
        MotionSnapshot snap;
        snap.timestamp = static_cast<double>(QDateTime::currentMSecsSinceEpoch());
        if (hasAccel) {
            if (auto* r = accel.reading()) {
                snap.acceleration = AccelerationSample{r->x(), r->y(), r->z()};
            }
        }
        if (hasGyro) {
            if (auto* r = gyro.reading()) {
                snap.rotationRate = RotationRateSample{r->x(), r->y(), r->z()};
            }
        }
        if (isValidMotionSnapshot(snap)) {
            return snap;
        }
#endif
        return std::nullopt;
    }
};

} // namespace

QtMotionCapability::QtMotionCapability()
    : m_provider(std::make_shared<DefaultQtMotionProvider>()) {}

QtMotionCapability::QtMotionCapability(std::shared_ptr<MotionProvider> provider)
    : m_provider(provider ? std::move(provider) : std::make_shared<DefaultQtMotionProvider>()) {}

bool QtMotionCapability::hasQtSensorsBackend() {
#ifdef FYRE_HAS_QT_SENSORS
    return true;
#else
    return false;
#endif
}

QJsonObject QtMotionCapability::invoke(const QString& method, const QJsonObject& /*payload*/) {
    if (method != QLatin1StringView("requestCurrentMotion")) {
        return QJsonObject{
            {QStringLiteral("error"), QStringLiteral("UNSUPPORTED_METHOD")},
            {QStringLiteral("message"), QStringLiteral("Unknown motion method '%1'.").arg(method)},
        };
    }

    if (m_provider->isPermissionDenied()) {
        return QJsonObject{
            {QStringLiteral("error"), QStringLiteral("permission_denied")},
        };
    }

    if (!m_provider->isAvailable()) {
        return QJsonObject{
            {QStringLiteral("error"), QStringLiteral("unavailable")},
        };
    }

    const auto snap = m_provider->currentMotion();
    if (!snap.has_value() || !isValidMotionSnapshot(*snap)) {
        return QJsonObject{
            {QStringLiteral("error"), QStringLiteral("unavailable")},
        };
    }

    return QJsonObject{
        {QStringLiteral("acceleration"), QJsonObject{
            {QStringLiteral("x"), snap->acceleration.x},
            {QStringLiteral("y"), snap->acceleration.y},
            {QStringLiteral("z"), snap->acceleration.z},
        }},
        {QStringLiteral("rotationRate"), QJsonObject{
            {QStringLiteral("alpha"), snap->rotationRate.alpha},
            {QStringLiteral("beta"), snap->rotationRate.beta},
            {QStringLiteral("gamma"), snap->rotationRate.gamma},
        }},
        {QStringLiteral("timestamp"), snap->timestamp},
    };
}

} // namespace fyre::motion
