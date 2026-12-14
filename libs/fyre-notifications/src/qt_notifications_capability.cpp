#include "fyre/notifications/qt_notifications_capability.h"

#include <QCoreApplication>
#include <QMetaObject>
#include <QThread>
#include <QUuid>

#ifdef FYRE_HAS_QT_WIDGETS
#include <QApplication>
#include <QIcon>
#include <QPixmap>
#include <QPointer>
#include <QSystemTrayIcon>
#endif

#if defined(FYRE_HAS_QT_DBUS) && defined(Q_OS_LINUX)
#include <QDBusInterface>
#endif

namespace fyre::notifications {

namespace {

QString normalizePermissionStatus(const QString& raw) {
    const QString s = raw.trimmed().toLower();
    if (s == QLatin1StringView("granted") || s == QLatin1StringView("denied")
        || s == QLatin1StringView("undetermined")) {
        return s;
    }
    return QStringLiteral("denied");
}

class DefaultQtNotificationProvider final : public NotificationProvider {
public:
    ~DefaultQtNotificationProvider() override {
#ifdef FYRE_HAS_QT_WIDGETS
        if (!m_trayIcon.isNull()) {
            m_trayIcon->hide();
            m_trayIcon->deleteLater();
        }
#endif
    }

    QString requestPermission() override {
        return QStringLiteral("granted");
    }

    bool post(const NotificationSpec& spec) override {
        if (spec.title.trimmed().isEmpty()) {
            return false;
        }

#if defined(FYRE_HAS_QT_DBUS) && defined(Q_OS_LINUX)
        QDBusInterface iface(
            QStringLiteral("org.freedesktop.Notifications"),
            QStringLiteral("/org/freedesktop/Notifications"),
            QStringLiteral("org.freedesktop.Notifications"));
        if (iface.isValid()) {
            iface.call(
                QStringLiteral("Notify"),
                QCoreApplication::applicationName(),
                static_cast<uint>(0),
                QString(),
                spec.title,
                spec.body,
                QStringList(),
                QVariantMap(),
                5000);
            return true;
        }
#endif

#ifdef FYRE_HAS_QT_WIDGETS
        if (QCoreApplication* app = QCoreApplication::instance()) {
            auto deliver = [this, spec]() -> bool {
                if (qobject_cast<QApplication*>(QCoreApplication::instance()) != nullptr
                    && QSystemTrayIcon::isSystemTrayAvailable()) {
                    if (m_trayIcon.isNull()) {
                        m_trayIcon = new QSystemTrayIcon(QCoreApplication::instance());
                        QIcon icon = QApplication::windowIcon();
                        if (icon.isNull()) {
                            QPixmap px(16, 16);
                            px.fill(Qt::transparent);
                            icon = QIcon(px);
                        }
                        m_trayIcon->setIcon(icon);
                    }
                    if (!m_trayIcon->isVisible()) {
                        m_trayIcon->show();
                    }
                    m_trayIcon->showMessage(spec.title, spec.body);
                    return true;
                }
                return false;
            };
            if (QThread::currentThread() == app->thread()) {
                return deliver();
            }
            bool delivered = false;
            QMetaObject::invokeMethod(
                app,
                [&delivered, &deliver]() { delivered = deliver(); },
                Qt::BlockingQueuedConnection);
            return delivered;
        }
#endif
        return false;
    }

private:
#ifdef FYRE_HAS_QT_WIDGETS
    QPointer<QSystemTrayIcon> m_trayIcon;
#endif
};

} // namespace

QtNotificationsCapability::QtNotificationsCapability()
    : m_provider(std::make_shared<DefaultQtNotificationProvider>()) {}

QtNotificationsCapability::QtNotificationsCapability(std::shared_ptr<NotificationProvider> provider)
    : m_provider(provider ? std::move(provider) : std::make_shared<DefaultQtNotificationProvider>()) {}

QJsonObject QtNotificationsCapability::invoke(const QString& method, const QJsonObject& payload) {
    if (method == QLatin1StringView("requestPermission")) {
        return QJsonObject{
            {QStringLiteral("status"), normalizePermissionStatus(m_provider->requestPermission())},
        };
    }

    if (method == QLatin1StringView("post")) {
        const QJsonValue titleVal = payload.value(QStringLiteral("title"));
        if (!titleVal.isString() || titleVal.toString().trimmed().isEmpty()) {
            return QJsonObject{
                {QStringLiteral("error"), QStringLiteral("INVALID_PAYLOAD")},
                {QStringLiteral("message"), QStringLiteral("fyre.notifications.post requires a non-empty string 'title'.")},
            };
        }

        NotificationSpec spec;
        spec.title = titleVal.toString();
        spec.body = payload.value(QStringLiteral("body")).toString();
        spec.id = payload.value(QStringLiteral("id")).toString().trimmed();
        if (spec.id.isEmpty()) {
            spec.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
        }

        const bool delivered = m_provider->post(spec);
        return QJsonObject{
            {QStringLiteral("delivered"), delivered},
            {QStringLiteral("id"), spec.id},
        };
    }

    return QJsonObject{
        {QStringLiteral("error"), QStringLiteral("UNSUPPORTED_METHOD")},
        {QStringLiteral("message"), QStringLiteral("Unknown notifications method '%1'.").arg(method)},
    };
}

} // namespace fyre::notifications
