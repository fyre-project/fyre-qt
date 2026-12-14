#include "fyre/location/qt_location_capability.h"

#include <QDateTime>

#include <cmath>

#ifdef FYRE_HAS_QT_POSITIONING
#include <QGeoPositionInfo>
#include <QGeoPositionInfoSource>
#endif

namespace fyre::location {

namespace {

bool isValidCoordinate(const LocationCoordinate& pos) {
    if (!std::isfinite(pos.latitude) || !std::isfinite(pos.longitude)
        || !std::isfinite(pos.accuracy) || !std::isfinite(pos.timestamp)) {
        return false;
    }
    if (pos.latitude < -90.0 || pos.latitude > 90.0) {
        return false;
    }
    if (pos.longitude < -180.0 || pos.longitude > 180.0) {
        return false;
    }
    if (pos.accuracy < 0.0) {
        return false;
    }
    return true;
}

class DefaultQtLocationProvider final : public LocationProvider {
public:
    QString authorizationStatus() const override {
#ifdef FYRE_HAS_QT_POSITIONING
        std::unique_ptr<QGeoPositionInfoSource> source(QGeoPositionInfoSource::createDefaultSource(nullptr));
        if (source != nullptr) {
            return QStringLiteral("granted");
        }
#endif
        return QStringLiteral("unavailable");
    }

    std::optional<LocationCoordinate> currentPosition(bool /*enableHighAccuracy*/, double /*timeoutMs*/) override {
#ifdef FYRE_HAS_QT_POSITIONING
        std::unique_ptr<QGeoPositionInfoSource> source(QGeoPositionInfoSource::createDefaultSource(nullptr));
        if (source != nullptr) {
            const QGeoPositionInfo info = source->lastKnownPosition();
            if (info.isValid()) {
                const QGeoCoordinate c = info.coordinate();
                LocationCoordinate out;
                out.latitude = c.latitude();
                out.longitude = c.longitude();
                const double acc = info.hasAttribute(QGeoPositionInfo::HorizontalAccuracy)
                    ? info.attribute(QGeoPositionInfo::HorizontalAccuracy)
                    : 0.0;
                out.accuracy = acc;
                out.timestamp = static_cast<double>(
                    info.timestamp().isValid() ? info.timestamp().toMSecsSinceEpoch()
                                               : QDateTime::currentMSecsSinceEpoch());
                if (isValidCoordinate(out)) {
                    return out;
                }
            }
        }
#endif
        return std::nullopt;
    }
};

} // namespace

QtGeolocationCapability::QtGeolocationCapability()
    : m_provider(std::make_shared<DefaultQtLocationProvider>()) {}

QtGeolocationCapability::QtGeolocationCapability(std::shared_ptr<LocationProvider> provider)
    : m_provider(provider ? std::move(provider) : std::make_shared<DefaultQtLocationProvider>()) {}

bool QtGeolocationCapability::hasQtPositioningBackend() {
#ifdef FYRE_HAS_QT_POSITIONING
    return true;
#else
    return false;
#endif
}

QJsonObject QtGeolocationCapability::invoke(const QString& method, const QJsonObject& payload) {
    if (method != QLatin1StringView("getCurrentPosition")) {
        return QJsonObject{
            {QStringLiteral("error"), QStringLiteral("UNSUPPORTED_METHOD")},
            {QStringLiteral("message"), QStringLiteral("Unknown geolocation method '%1'.").arg(method)},
        };
    }

    const QString status = m_provider->authorizationStatus().trimmed().toLower();
    if (status == QLatin1StringView("denied") || status == QLatin1StringView("permission_denied")) {
        return QJsonObject{
            {QStringLiteral("error"), QStringLiteral("permission_denied")},
        };
    }
    if (status == QLatin1StringView("unavailable")) {
        return QJsonObject{
            {QStringLiteral("error"), QStringLiteral("unavailable")},
        };
    }

    const bool enableHighAccuracy = payload.value(QStringLiteral("enableHighAccuracy")).toBool(false);
    const double timeoutMs = payload.value(QStringLiteral("timeoutMs")).toDouble(10000.0);
    if (!std::isfinite(timeoutMs) || timeoutMs < 0.0) {
        return QJsonObject{
            {QStringLiteral("error"), QStringLiteral("INVALID_PAYLOAD")},
            {QStringLiteral("message"), QStringLiteral("timeoutMs must be a non-negative finite number.")},
        };
    }

    const auto pos = m_provider->currentPosition(enableHighAccuracy, timeoutMs);
    if (!pos.has_value() || !isValidCoordinate(*pos)) {
        return QJsonObject{
            {QStringLiteral("error"), QStringLiteral("unavailable")},
        };
    }

    return QJsonObject{
        {QStringLiteral("latitude"), pos->latitude},
        {QStringLiteral("longitude"), pos->longitude},
        {QStringLiteral("accuracy"), pos->accuracy},
        {QStringLiteral("timestamp"), pos->timestamp},
    };
}

} // namespace fyre::location
