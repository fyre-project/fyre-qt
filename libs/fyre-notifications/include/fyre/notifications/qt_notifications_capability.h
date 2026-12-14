#pragma once

#include "fyre/qt/fyre_capabilities.h"

#include <QString>

#include <memory>

namespace fyre::notifications {

struct NotificationSpec {
    QString id;
    QString title;
    QString body;
};

class NotificationProvider {
public:
    virtual ~NotificationProvider() = default;
    // Returns canonical status: "granted", "denied", or "undetermined".
    [[nodiscard]] virtual QString requestPermission() = 0;
    [[nodiscard]] virtual bool post(const NotificationSpec& spec) = 0;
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
