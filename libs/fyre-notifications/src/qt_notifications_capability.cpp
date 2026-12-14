#include "fyre/notifications/qt_notifications_capability.h"

#include <QCoreApplication>
#include <QHash>
#include <QJsonArray>
#include <QMutex>
#include <QMutexLocker>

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

    bool requestPermission() override {
        return true;
    }

    bool schedule(const NotificationSpec& spec) override {
        if (spec.id.isEmpty()) {
            return false;
        }
        {
            QMutexLocker locker(&m_mutex);
            m_pending.insert(spec.id, spec);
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
#endif
        return true;
    }

    bool cancel(const QString& id) override {
        QMutexLocker locker(&m_mutex);
        return m_pending.remove(id) > 0;
    }

    QStringList pendingIds() const override {
        QMutexLocker locker(&m_mutex);
        QStringList ids = m_pending.keys();
        ids.sort(Qt::CaseSensitive);
        return ids;
    }

private:
    mutable QMutex m_mutex;
    QHash<QString, NotificationSpec> m_pending;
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
            {QStringLiteral("ok"), true},
            {QStringLiteral("granted"), m_provider->requestPermission()},
        };
    }
    if (method == QLatin1StringView("schedule")) {
        NotificationSpec spec;
        spec.id = payload.value(QStringLiteral("id")).toString();
        spec.title = payload.value(QStringLiteral("title")).toString();
        spec.body = payload.value(QStringLiteral("body")).toString();
        spec.delayMs = std::max(0, payload.value(QStringLiteral("delayMs")).toInt(0));
        if (spec.id.isEmpty()) {
            return QJsonObject{
                {QStringLiteral("ok"), false},
                {QStringLiteral("error"), QStringLiteral("INVALID_ID")},
                {QStringLiteral("message"), QStringLiteral("Notification id is required.")},
            };
        }
        const bool ok = m_provider->schedule(spec);
        return QJsonObject{
            {QStringLiteral("ok"), ok},
            {QStringLiteral("scheduled"), ok},
            {QStringLiteral("id"), spec.id},
        };
    }
    if (method == QLatin1StringView("cancel")) {
        const QString id = payload.value(QStringLiteral("id")).toString();
        return QJsonObject{
            {QStringLiteral("ok"), true},
            {QStringLiteral("cancelled"), m_provider->cancel(id)},
        };
    }
    if (method == QLatin1StringView("listPending")) {
        QJsonArray arr;
        for (const QString& id : m_provider->pendingIds()) {
            arr.append(id);
        }
        return QJsonObject{
            {QStringLiteral("ok"), true},
            {QStringLiteral("ids"), arr},
        };
    }
    return QJsonObject{
        {QStringLiteral("ok"), false},
        {QStringLiteral("error"), QStringLiteral("UNSUPPORTED_METHOD")},
        {QStringLiteral("message"), QStringLiteral("Unknown notifications method '%1'.").arg(method)},
    };
}

} // namespace fyre::notifications
