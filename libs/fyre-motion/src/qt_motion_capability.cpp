#include "fyre/motion/qt_motion_capability.h"

#include <QDateTime>

#ifdef FYRE_HAS_QT_SENSORS
#include <QAccelerometer>
#include <QGyroscope>
#endif

namespace fyre::motion {

namespace {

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

    std::optional<MotionReading> accelerometerReading() override {
#ifdef FYRE_HAS_QT_SENSORS
        QAccelerometer accel;
        if (accel.connectToBackend() && accel.start()) {
            if (auto* r = accel.reading()) {
                return MotionReading{r->x(), r->y(), r->z(), QDateTime::currentMSecsSinceEpoch()};
            }
        }
#endif
        return std::nullopt;
    }

    std::optional<MotionReading> gyroscopeReading() override {
#ifdef FYRE_HAS_QT_SENSORS
        QGyroscope gyro;
        if (gyro.connectToBackend() && gyro.start()) {
            if (auto* r = gyro.reading()) {
                return MotionReading{r->x(), r->y(), r->z(), QDateTime::currentMSecsSinceEpoch()};
            }
        }
#endif
        return std::nullopt;
    }
};

QJsonObject readingToJson(const std::optional<MotionReading>& reading, const QString& sensorName) {
    if (!reading.has_value()) {
        return QJsonObject{
            {QStringLiteral("ok"), false},
            {QStringLiteral("error"), QStringLiteral("SENSOR_UNAVAILABLE")},
            {QStringLiteral("message"), QStringLiteral("No %1 reading available.").arg(sensorName)},
        };
    }
    return QJsonObject{
        {QStringLiteral("ok"), true},
        {QStringLiteral("x"), reading->x},
        {QStringLiteral("y"), reading->y},
        {QStringLiteral("z"), reading->z},
        {QStringLiteral("timestampMs"), static_cast<double>(reading->timestampMs)},
    };
}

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
    if (method == QLatin1StringView("isAvailable")) {
        return QJsonObject{
            {QStringLiteral("ok"), true},
            {QStringLiteral("available"), m_provider->isAvailable()},
            {QStringLiteral("backendAvailable"), hasQtSensorsBackend()},
        };
    }
    if (method == QLatin1StringView("getAccelerometer")) {
        return readingToJson(m_provider->accelerometerReading(), QStringLiteral("accelerometer"));
    }
    if (method == QLatin1StringView("getGyroscope")) {
        return readingToJson(m_provider->gyroscopeReading(), QStringLiteral("gyroscope"));
    }
    return QJsonObject{
        {QStringLiteral("ok"), false},
        {QStringLiteral("error"), QStringLiteral("UNSUPPORTED_METHOD")},
        {QStringLiteral("message"), QStringLiteral("Unknown motion method '%1'.").arg(method)},
    };
}

} // namespace fyre::motion
