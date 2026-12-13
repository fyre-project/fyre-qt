#pragma once

#include "fyre/qt/fyre_capabilities.h"

#include <QString>
#include <QStringList>

namespace fyre::notifications {

struct NotificationSpec {
    QString id;
    QString title;
    QString body;
    int delayMs = 0;
};

class NotificationProvider {
public:
    virtual ~NotificationProvider() = default;
    [[nodiscard]] virtual bool requestPermission() = 0;
    [[nodiscard]] virtual bool schedule(const NotificationSpec& spec) = 0;
    [[nodiscard]] virtual bool cancel(const QString& id) = 0;
    [[nodiscard]] virtual QStringList pendingIds() const = 0;
};

class QtNotificationsCapability final : public fyre::qt::FyreCapabilityProvider {
public:
    QtNotificationsCapability();
    explicit QtNotificationsCapability(std::shared_ptr<NotificationProvider> provider);
    ~QtNotificationsCapability() override = default;

    [[nodiscard]] QString capabilityId() const override { return QStringLiteral("fyre.notifications"); }
    [[nodiscard]] QJsonObject invoke(const QString& method, const QJsonObject& payload) override;

private:
    std::shared_ptr<NotificationProvider> m_provider;
};

} // namespace fyre::notifications
