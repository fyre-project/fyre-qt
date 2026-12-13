#include "fyre/location/qt_location_capability.h"

#include <QDateTime>

#ifdef FYRE_HAS_QT_POSITIONING
#include <QGeoPositionInfo>
#include <QGeoPositionInfoSource>
#endif

namespace fyre::location {

namespace {

class DefaultQtLocationProvider final : public LocationProvider {
public:
    QString authorizationStatus() const override {
#ifdef FYRE_HAS_QT_POSITIONING
        auto* source = QGeoPositionInfoSource::createDefaultSource(nullptr);
        if (source != nullptr) {
            delete source;
            return QStringLiteral("authorized");
        }
#endif
        return QStringLiteral("unavailable");
    }

    bool requestPermission() override {
        return authorizationStatus() == QLatin1StringView("authorized");
    }

    std::optional<LocationCoordinate> currentPosition() override {
#ifdef FYRE_HAS_QT_POSITIONING
        std::unique_ptr<QGeoPositionInfoSource> source(QGeoPositionInfoSource::createDefaultSource(nullptr));
        if (source != nullptr) {
            const QGeoPositionInfo info = source->lastKnownPosition();
            if (info.isValid()) {
                const QGeoCoordinate c = info.coordinate();
                LocationCoordinate out;
                out.latitude = c.latitude();
                out.longitude = c.longitude();
                out.altitude = c.altitude();
                out.horizontalAccuracy = info.attribute(QGeoPositionInfo::HorizontalAccuracy);
                out.timestampMs = info.timestamp().toMSecsSinceEpoch();
                return out;
            }
        }
#endif
        return std::nullopt;
    }
};

} // namespace

QtLocationCapability::QtLocationCapability()
    : m_provider(std::make_shared<DefaultQtLocationProvider>()) {}

QtLocationCapability::QtLocationCapability(std::shared_ptr<LocationProvider> provider)
    : m_provider(provider ? std::move(provider) : std::make_shared<DefaultQtLocationProvider>()) {}

bool QtLocationCapability::hasQtPositioningBackend() {
#ifdef FYRE_HAS_QT_POSITIONING
    return true;
#else
    return false;
#endif
}

QJsonObject QtLocationCapability::invoke(const QString& method, const QJsonObject& /*payload*/) {
    if (method == QLatin1StringView("authorizationStatus")) {
        return QJsonObject{
            {QStringLiteral("ok"), true},
            {QStringLiteral("status"), m_provider->authorizationStatus()},
            {QStringLiteral("backendAvailable"), hasQtPositioningBackend()},
        };
    }
    if (method == QLatin1StringView("requestPermission")) {
        const bool granted = m_provider->requestPermission();
        return QJsonObject{
            {QStringLiteral("ok"), true},
            {QStringLiteral("granted"), granted},
            {QStringLiteral("status"), m_provider->authorizationStatus()},
        };
    }
    if (method == QLatin1StringView("getCurrentPosition")) {
        const auto pos = m_provider->currentPosition();
        if (!pos.has_value()) {
            return QJsonObject{
                {QStringLiteral("ok"), false},
                {QStringLiteral("error"), QStringLiteral("POSITION_UNAVAILABLE")},
                {QStringLiteral("message"), QStringLiteral("No position fix available.")},
            };
        }
        return QJsonObject{
            {QStringLiteral("ok"), true},
            {QStringLiteral("latitude"), pos->latitude},
            {QStringLiteral("longitude"), pos->longitude},
            {QStringLiteral("altitude"), pos->altitude},
            {QStringLiteral("accuracy"), pos->horizontalAccuracy},
            {QStringLiteral("timestampMs"), static_cast<double>(pos->timestampMs)},
        };
    }
    return QJsonObject{
        {QStringLiteral("ok"), false},
        {QStringLiteral("error"), QStringLiteral("UNSUPPORTED_METHOD")},
        {QStringLiteral("message"), QStringLiteral("Unknown location method '%1'.").arg(method)},
    };
}

} // namespace fyre::location
