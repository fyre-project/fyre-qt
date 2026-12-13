#include "fyre/location/qt_location_capability.h"
#include "fyre/motion/qt_motion_capability.h"
#include "fyre/notifications/qt_notifications_capability.h"
#include "fyre/qt/fyre_qt.h"

#include <QJsonDocument>
#include <QJsonObject>
#include <QTest>

#include <memory>

using namespace fyre::qt;
using namespace fyre::location;
using namespace fyre::motion;
using namespace fyre::notifications;

namespace {

class FakeLocationProvider final : public LocationProvider {
public:
    QString status = QStringLiteral("notDetermined");
    LocationCoordinate coord{42.3601, -71.0589, 12.0, 5.0, 1700000000000LL};

    QString authorizationStatus() const override { return status; }
    bool requestPermission() override {
        status = QStringLiteral("authorized");
        return true;
    }
    std::optional<LocationCoordinate> currentPosition() override {
        if (status != QLatin1StringView("authorized")) {
            return std::nullopt;
        }
        return coord;
    }
};

class FakeMotionProvider final : public MotionProvider {
public:
    bool isAvailable() const override { return true; }
    std::optional<MotionReading> accelerometerReading() override {
        return MotionReading{0.12, -9.81, 0.04, 1700000000100LL};
    }
    std::optional<MotionReading> gyroscopeReading() override {
        return MotionReading{0.01, 0.02, -0.03, 1700000000200LL};
    }
};

class FakeNotificationProvider final : public NotificationProvider {
public:
    bool permitted = false;
    QStringList scheduled;

    bool requestPermission() override {
        permitted = true;
        return true;
    }
    bool schedule(const NotificationSpec& spec) override {
        if (!permitted || spec.id.isEmpty()) {
            return false;
        }
        if (!scheduled.contains(spec.id)) {
            scheduled.append(spec.id);
        }
        return true;
    }
    bool cancel(const QString& id) override {
        return scheduled.removeAll(id) > 0;
    }
    QStringList pendingIds() const override { return scheduled; }
};

QJsonObject parseJson(const QString& raw) {
    return QJsonDocument::fromJson(raw.toUtf8()).object();
}

} // namespace

class FyreCapabilitiesTests : public QObject {
    Q_OBJECT

private slots:
    void testOptInLocationCapabilityThroughEngineAndCraneHook() {
        FyreEngine engine;
        auto provider = std::make_shared<FakeLocationProvider>();
        engine.registerCapability(std::make_shared<QtLocationCapability>(provider));

        QVERIFY(engine.registeredCapabilityIds().contains(QStringLiteral("fyre.location")));
        const auto manifest = engine.host()->queryDialectManifest();
        QVERIFY(manifest.has_value());
        QVERIFY(manifest->capabilityIds.contains(QStringLiteral("fyre.location")));

        const auto permResp = engine.host()->invokeCapability(
            QStringLiteral("fyre.location"), QStringLiteral("requestPermission"), QStringLiteral("{}"));
        QVERIFY(permResp.has_value());
        QVERIFY(parseJson(*permResp).value(QStringLiteral("granted")).toBool());

        const auto posResp = engine.host()->invokeCapability(
            QStringLiteral("fyre.location"), QStringLiteral("getCurrentPosition"), QStringLiteral("{}"));
        QVERIFY(posResp.has_value());
        const QJsonObject obj = parseJson(*posResp);
        QVERIFY(obj.value(QStringLiteral("ok")).toBool());
        QCOMPARE(obj.value(QStringLiteral("latitude")).toDouble(), 42.3601);
        QCOMPARE(obj.value(QStringLiteral("longitude")).toDouble(), -71.0589);

        QVERIFY(engine.unregisterCapability(QStringLiteral("fyre.location")));
        QVERIFY(!engine.registeredCapabilityIds().contains(QStringLiteral("fyre.location")));
    }

    void testOptInMotionCapabilityThroughEngineAndCraneHook() {
        FyreEngine engine;
        auto provider = std::make_shared<FakeMotionProvider>();
        engine.registerCapability(std::make_shared<QtMotionCapability>(provider));

        const auto avail = engine.host()->invokeCapability(
            QStringLiteral("fyre.motion"), QStringLiteral("isAvailable"), QStringLiteral("{}"));
        QVERIFY(avail.has_value());
        QVERIFY(parseJson(*avail).value(QStringLiteral("available")).toBool());

        const auto accel = engine.host()->invokeCapability(
            QStringLiteral("fyre.motion"), QStringLiteral("getAccelerometer"), QStringLiteral("{}"));
        QVERIFY(accel.has_value());
        QCOMPARE(parseJson(*accel).value(QStringLiteral("y")).toDouble(), -9.81);

        const auto gyro = engine.host()->invokeCapability(
            QStringLiteral("fyre.motion"), QStringLiteral("getGyroscope"), QStringLiteral("{}"));
        QVERIFY(gyro.has_value());
        QCOMPARE(parseJson(*gyro).value(QStringLiteral("z")).toDouble(), -0.03);
    }

    void testOptInNotificationsCapabilityThroughEngineAndCraneHook() {
        FyreEngine engine;
        auto provider = std::make_shared<FakeNotificationProvider>();
        engine.registerCapability(std::make_shared<QtNotificationsCapability>(provider));

        const auto perm = engine.host()->invokeCapability(
            QStringLiteral("fyre.notifications"), QStringLiteral("requestPermission"), QStringLiteral("{}"));
        QVERIFY(perm.has_value() && parseJson(*perm).value(QStringLiteral("granted")).toBool());

        const auto sched = engine.host()->invokeCapability(
            QStringLiteral("fyre.notifications"),
            QStringLiteral("schedule"),
            QStringLiteral("{\"id\":\"n1\",\"title\":\"Deploy Done\",\"body\":\"All checks green\"}"));
        QVERIFY(sched.has_value() && parseJson(*sched).value(QStringLiteral("scheduled")).toBool());

        const auto list1 = engine.host()->invokeCapability(
            QStringLiteral("fyre.notifications"), QStringLiteral("listPending"), QStringLiteral("{}"));
        QVERIFY(list1.has_value() && list1->contains(QStringLiteral("n1")));

        const auto cancel = engine.host()->invokeCapability(
            QStringLiteral("fyre.notifications"), QStringLiteral("cancel"),
            QStringLiteral("{\"id\":\"n1\"}"));
        QVERIFY(cancel.has_value() && parseJson(*cancel).value(QStringLiteral("cancelled")).toBool());
    }
};

QTEST_MAIN(FyreCapabilitiesTests)
#include "fyre_capabilities_tests.moc"
