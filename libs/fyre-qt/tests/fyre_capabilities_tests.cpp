#include "fyre/location/qt_location_capability.h"
#include "fyre/motion/qt_motion_capability.h"
#include "fyre/notifications/qt_notifications_capability.h"
#include "fyre/qt/fyre_qt.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTest>

#include <algorithm>
#include <cmath>
#include <limits>
#include <memory>
#include <string>

using namespace fyre::qt;
using namespace fyre::location;
using namespace fyre::motion;
using namespace fyre::notifications;

namespace {

class FakeGeolocationProvider final : public LocationProvider {
public:
    QString status = QStringLiteral("granted");
    std::optional<LocationCoordinate> coord = LocationCoordinate{42.3601, -71.0589, 5.0, 1700000000000.0};

    QString authorizationStatus() const override { return status; }
    std::optional<LocationCoordinate> currentPosition(bool, double) override {
        if (status != QLatin1StringView("granted")) {
            return std::nullopt;
        }
        return coord;
    }
};

class FakeMotionProvider final : public MotionProvider {
public:
    bool available = true;
    bool denied = false;
    std::optional<MotionSnapshot> snapshot = MotionSnapshot{
        AccelerationSample{0.12, -9.81, 0.04},
        RotationRateSample{0.01, 0.02, -0.03},
        1700000000100.0,
    };

    bool isAvailable() const override { return available; }
    bool isPermissionDenied() const override { return denied; }
    std::optional<MotionSnapshot> currentMotion() override {
        if (!available || denied) {
            return std::nullopt;
        }
        return snapshot;
    }
};

class FakeNotificationProvider final : public NotificationProvider {
public:
    QString permissionStatus = QStringLiteral("granted");
    QStringList postedIds;

    QString requestPermission() override { return permissionStatus; }
    bool post(const NotificationSpec& spec) override {
        if (permissionStatus != QLatin1StringView("granted") || spec.title.isEmpty()) {
            return false;
        }
        postedIds.append(spec.id);
        return true;
    }
};

class AliasProbeCapability final : public FyreCapabilityProvider {
public:
    explicit AliasProbeCapability(QString id) : m_id(std::move(id)) {}
    QString capabilityId() const override { return m_id; }
    QJsonObject invoke(const QString&, const QJsonObject&) override { return {}; }

private:
    QString m_id;
};

QJsonObject parseJson(const std::string& raw) {
    return QJsonDocument::fromJson(QByteArray::fromStdString(raw)).object();
}

} // namespace

class FyreCapabilitiesTests : public QObject {
    Q_OBJECT

private slots:
    void testForbiddenCapabilityAliasesRejected() {
        FyreEngine engine;
        const QStringList forbidden = {
            QStringLiteral("clipboard"),
            QStringLiteral("filePicker"),
            QStringLiteral("file_picker"),
            QStringLiteral("file-picker"),
            QStringLiteral("fyre.file_picker"),
            QStringLiteral("fyre.file-picker"),
            QStringLiteral("share"),
            QStringLiteral("haptics"),
            QStringLiteral("location"),
            QStringLiteral("fyre.location"),
            QStringLiteral("geolocation"),
            QStringLiteral("motion"),
            QStringLiteral("notifications"),
            QStringLiteral("fyre.notification"),
        };

        for (const QString& alias : forbidden) {
            QVERIFY2(FyreCapabilityRegistry::isForbiddenCapabilityAlias(alias), qPrintable(alias));
            QVERIFY2(!engine.registerCapability(std::make_shared<AliasProbeCapability>(alias)), qPrintable(alias));
        }
    }

    void testTierACanonicalCapabilitiesSchemasAndSecurity() {
        FyreEngine engine;

        QString clipboardText;
        QVERIFY(engine.registerCapability(std::make_shared<QtClipboardCapability>(
            [&]() -> std::optional<QString> {
                if (clipboardText.isEmpty()) return std::nullopt;
                return clipboardText;
            },
            [&](const QString& text) {
                clipboardText = text;
                return true;
            })));

        QVERIFY(engine.registerCapability(std::make_shared<QtFilePickerCapability>(
            [](const QJsonObject&) -> std::vector<PickedFileInfo> {
                return {PickedFileInfo{
                    QStringLiteral("demo.vml"),
                    QStringLiteral("file:///tmp/demo.vml"),
                    QStringLiteral("text/qt+vml"),
                    128,
                }};
            })));

        QString sharedUrl;
        QVERIFY(engine.registerCapability(std::make_shared<QtShareCapability>(
            [&](const QString&, const QString&, const QString& url) {
                sharedUrl = url;
                return true;
            })));

        QString lastHapticStyle;
        QVERIFY(engine.registerCapability(std::make_shared<QtHapticsCapability>(
            [&](const QString& style) {
                lastHapticStyle = style;
                return true;
            })));

        std::string out;

        // fyre.clipboard: read/write
        QCOMPARE(engine.host()->invokeCapability("fyre.clipboard", "read", "{}", out), fyre::bridge::Status::Ok);
        QVERIFY(parseJson(out).contains(QStringLiteral("text")));
        QVERIFY(parseJson(out).value(QStringLiteral("text")).isNull());

        QCOMPARE(engine.host()->invokeCapability("fyre.clipboard", "write", "{\"text\":\"hello-fyre\"}", out),
                 fyre::bridge::Status::Ok);
        QCOMPARE(parseJson(out).value(QStringLiteral("ok")).toBool(), true);
        QCOMPARE(clipboardText, QStringLiteral("hello-fyre"));

        QCOMPARE(engine.host()->invokeCapability("fyre.clipboard", "read", "{}", out), fyre::bridge::Status::Ok);
        QCOMPARE(parseJson(out).value(QStringLiteral("text")).toString(), QStringLiteral("hello-fyre"));

        // fyre.filePicker: pick + forbidden methods rejected
        QCOMPARE(engine.host()->invokeCapability("fyre.filePicker", "pick", "{\"multiple\":false}", out),
                 fyre::bridge::Status::Ok);
        const QJsonObject pickObj = parseJson(out);
        QCOMPARE(pickObj.value(QStringLiteral("cancelled")).toBool(), false);
        QCOMPARE(pickObj.value(QStringLiteral("files")).toArray().size(), 1);
        QCOMPARE(pickObj.value(QStringLiteral("files")).toArray().first().toObject().value(QStringLiteral("name")).toString(),
                 QStringLiteral("demo.vml"));

        for (const char* forbiddenMethod : {"list", "listDirectory", "readdir", "scan"}) {
            QCOMPARE(engine.host()->invokeCapability("fyre.filePicker", forbiddenMethod, "{}", out),
                     fyre::bridge::Status::Ok);
            const QJsonObject err = parseJson(out);
            QVERIFY2(err.contains(QStringLiteral("error")), forbiddenMethod);
        }

        // fyre.share: http/https allowed, file:// and javascript: rejected
        QCOMPARE(engine.host()->invokeCapability(
                     "fyre.share", "share", "{\"title\":\"Fyre\",\"url\":\"https://fyre.dev\"}", out),
                 fyre::bridge::Status::Ok);
        QCOMPARE(parseJson(out).value(QStringLiteral("shared")).toBool(), true);
        QCOMPARE(sharedUrl, QStringLiteral("https://fyre.dev"));

        for (const char* badUrl : {
                 "file:///etc/passwd",
                 "javascript:alert(1)",
                 "vbscript:msgbox(1)",
                 "intent://scan/#Intent;end",
                 "content://settings/secure",
                 "data:text/html,<script>alert(1)</script>",
             }) {
            const std::string payload = std::string("{\"url\":\"") + badUrl + "\"}";
            QCOMPARE(engine.host()->invokeCapability("fyre.share", "share", payload, out),
                     fyre::bridge::Status::Ok);
            const QJsonObject err = parseJson(out);
            QVERIFY2(err.contains(QStringLiteral("error")) && !err.value(QStringLiteral("shared")).toBool(), badUrl);
        }

        // fyre.haptics: all 7 canonical styles accepted, unknown rejected
        for (const char* style : {"light", "medium", "heavy", "selection", "success", "warning", "error"}) {
            const std::string payload = std::string("{\"style\":\"") + style + "\"}";
            QCOMPARE(engine.host()->invokeCapability("fyre.haptics", "trigger", payload, out),
                     fyre::bridge::Status::Ok);
            QCOMPARE(parseJson(out).value(QStringLiteral("ok")).toBool(), true);
            QCOMPARE(lastHapticStyle, QString::fromLatin1(style));
        }
        QCOMPARE(engine.host()->invokeCapability("fyre.haptics", "trigger", "{\"style\":\"earthquake\"}", out),
                 fyre::bridge::Status::Ok);
        QVERIFY(parseJson(out).contains(QStringLiteral("error")));
    }

    void testOptInGeolocationCapabilityCanonicalSchemaAndNoFakeCoords() {
        FyreEngine engine;
        auto provider = std::make_shared<FakeGeolocationProvider>();
        QVERIFY(engine.registerCapability(std::make_shared<QtGeolocationCapability>(provider)));

        QVERIFY(engine.registeredCapabilityIds().contains(QStringLiteral("fyre.geolocation")));
        const auto manifest = engine.craneMockHost()->queryDialectManifest();
        QVERIFY(manifest.has_value());
        QVERIFY(std::find(manifest->capabilityIds.begin(), manifest->capabilityIds.end(), "fyre.geolocation")
                != manifest->capabilityIds.end());

        std::string out;
        QCOMPARE(engine.host()->invokeCapability("fyre.geolocation", "getCurrentPosition", "{}", out),
                 fyre::bridge::Status::Ok);
        const QJsonObject okObj = parseJson(out);
        QCOMPARE(okObj.value(QStringLiteral("latitude")).toDouble(), 42.3601);
        QCOMPARE(okObj.value(QStringLiteral("longitude")).toDouble(), -71.0589);
        QCOMPARE(okObj.value(QStringLiteral("accuracy")).toDouble(), 5.0);
        QVERIFY(okObj.contains(QStringLiteral("timestamp")));

        // Permission denied returns canonical {"error":"permission_denied"}
        provider->status = QStringLiteral("denied");
        QCOMPARE(engine.host()->invokeCapability("fyre.geolocation", "getCurrentPosition", "{}", out),
                 fyre::bridge::Status::Ok);
        QCOMPARE(parseJson(out).value(QStringLiteral("error")).toString(), QStringLiteral("permission_denied"));

        // Non-finite or out-of-bounds readings MUST be rejected as unavailable
        provider->status = QStringLiteral("granted");
        provider->coord = LocationCoordinate{std::numeric_limits<double>::quiet_NaN(), 0.0, 5.0, 1.0};
        QCOMPARE(engine.host()->invokeCapability("fyre.geolocation", "getCurrentPosition", "{}", out),
                 fyre::bridge::Status::Ok);
        QCOMPARE(parseJson(out).value(QStringLiteral("error")).toString(), QStringLiteral("unavailable"));

        provider->coord = LocationCoordinate{95.0, 0.0, 5.0, 1.0};
        QCOMPARE(engine.host()->invokeCapability("fyre.geolocation", "getCurrentPosition", "{}", out),
                 fyre::bridge::Status::Ok);
        QCOMPARE(parseJson(out).value(QStringLiteral("error")).toString(), QStringLiteral("unavailable"));

        // Default backend without hardware NEVER returns fake static SF/Denver/Apple Park coords
        QtGeolocationCapability defaultGeo;
        const QJsonObject defResp = defaultGeo.invoke(QStringLiteral("getCurrentPosition"), {});
        if (!defResp.contains(QStringLiteral("error"))) {
            const double lat = defResp.value(QStringLiteral("latitude")).toDouble();
            const double lon = defResp.value(QStringLiteral("longitude")).toDouble();
            QVERIFY(std::isfinite(lat) && std::isfinite(lon));
            QVERIFY(!(std::abs(lat - 37.7749) < 0.001 && std::abs(lon - (-122.4194)) < 0.001));
            QVERIFY(!(std::abs(lat - 39.7392) < 0.001 && std::abs(lon - (-104.9903)) < 0.001));
            QVERIFY(!(std::abs(lat - 37.3346) < 0.001 && std::abs(lon - (-122.009)) < 0.001));
        } else {
            const QString e = defResp.value(QStringLiteral("error")).toString();
            QVERIFY(e == QLatin1StringView("unavailable") || e == QLatin1StringView("permission_denied"));
        }

        QVERIFY(engine.unregisterCapability(QStringLiteral("fyre.geolocation")));
        QVERIFY(!engine.registeredCapabilityIds().contains(QStringLiteral("fyre.geolocation")));
    }

    void testOptInMotionCapabilityCanonicalSchemaAndFiniteGuard() {
        FyreEngine engine;
        auto provider = std::make_shared<FakeMotionProvider>();
        QVERIFY(engine.registerCapability(std::make_shared<QtMotionCapability>(provider)));

        std::string out;
        QCOMPARE(engine.host()->invokeCapability("fyre.motion", "requestCurrentMotion", "{}", out),
                 fyre::bridge::Status::Ok);
        const QJsonObject obj = parseJson(out);
        QCOMPARE(obj.value(QStringLiteral("acceleration")).toObject().value(QStringLiteral("y")).toDouble(), -9.81);
        QCOMPARE(obj.value(QStringLiteral("rotationRate")).toObject().value(QStringLiteral("gamma")).toDouble(), -0.03);
        QVERIFY(obj.contains(QStringLiteral("timestamp")));

        // NaN / Inf MUST be rejected
        provider->snapshot = MotionSnapshot{
            AccelerationSample{std::numeric_limits<double>::infinity(), 0.0, 0.0},
            RotationRateSample{0.0, 0.0, 0.0},
            1.0,
        };
        QCOMPARE(engine.host()->invokeCapability("fyre.motion", "requestCurrentMotion", "{}", out),
                 fyre::bridge::Status::Ok);
        QCOMPARE(parseJson(out).value(QStringLiteral("error")).toString(), QStringLiteral("unavailable"));

        // Unavailable sensor returns {"error":"unavailable"}
        provider->available = false;
        QCOMPARE(engine.host()->invokeCapability("fyre.motion", "requestCurrentMotion", "{}", out),
                 fyre::bridge::Status::Ok);
        QCOMPARE(parseJson(out).value(QStringLiteral("error")).toString(), QStringLiteral("unavailable"));
    }

    void testOptInNotificationsCapabilityCanonicalSchema() {
        FyreEngine engine;
        auto provider = std::make_shared<FakeNotificationProvider>();
        QVERIFY(engine.registerCapability(std::make_shared<QtNotificationsCapability>(provider)));

        std::string out;
        QCOMPARE(engine.host()->invokeCapability("fyre.notifications", "requestPermission", "{}", out),
                 fyre::bridge::Status::Ok);
        QCOMPARE(parseJson(out).value(QStringLiteral("status")).toString(), QStringLiteral("granted"));

        QCOMPARE(engine.host()->invokeCapability(
                     "fyre.notifications",
                     "post",
                     "{\"id\":\"n1\",\"title\":\"Deploy Done\",\"body\":\"All checks green\"}",
                     out),
                 fyre::bridge::Status::Ok);
        const QJsonObject postObj = parseJson(out);
        QCOMPARE(postObj.value(QStringLiteral("delivered")).toBool(), true);
        QCOMPARE(postObj.value(QStringLiteral("id")).toString(), QStringLiteral("n1"));
        QVERIFY(provider->postedIds.contains(QStringLiteral("n1")));

        // Missing required title returns structured error
        QCOMPARE(engine.host()->invokeCapability("fyre.notifications", "post", "{\"body\":\"no title\"}", out),
                 fyre::bridge::Status::Ok);
        QVERIFY(parseJson(out).contains(QStringLiteral("error")));
    }
};

QTEST_MAIN(FyreCapabilitiesTests)
#include "fyre_capabilities_tests.moc"
