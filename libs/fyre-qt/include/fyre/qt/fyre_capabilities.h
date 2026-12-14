#pragma once

#include <QHash>
#include <QJsonObject>
#include <QMutex>
#include <QString>
#include <QStringList>

#include <functional>
#include <memory>
#include <optional>
#include <vector>

namespace fyre::qt {

class FyreCapabilityProvider {
public:
    virtual ~FyreCapabilityProvider() = default;

    [[nodiscard]] virtual QString capabilityId() const = 0;
    [[nodiscard]] virtual QJsonObject invoke(const QString& method, const QJsonObject& payload) = 0;
};

class QtClipboardCapability final : public FyreCapabilityProvider {
public:
    using ReadHandler = std::function<std::optional<QString>()>;
    using WriteHandler = std::function<bool(const QString&)>;

    QtClipboardCapability() = default;
    QtClipboardCapability(ReadHandler reader, WriteHandler writer);

    [[nodiscard]] QString capabilityId() const override { return QStringLiteral("fyre.clipboard"); }
    [[nodiscard]] QJsonObject invoke(const QString& method, const QJsonObject& payload) override;

private:
    ReadHandler m_reader;
    WriteHandler m_writer;
};

struct PickedFileInfo {
    QString name;
    QString uri;
    QString mimeType;
    qint64 size = -1;
};

class QtFilePickerCapability final : public FyreCapabilityProvider {
public:
    using PickHandler = std::function<std::vector<PickedFileInfo>(const QJsonObject& options)>;

    QtFilePickerCapability() = default;
    explicit QtFilePickerCapability(PickHandler pickHandler);

    [[nodiscard]] QString capabilityId() const override { return QStringLiteral("fyre.filePicker"); }
    [[nodiscard]] QJsonObject invoke(const QString& method, const QJsonObject& payload) override;

private:
    PickHandler m_pickHandler;
};

class QtShareCapability final : public FyreCapabilityProvider {
public:
    using ShareHandler = std::function<bool(const QString& title, const QString& text, const QString& url)>;

    QtShareCapability() = default;
    explicit QtShareCapability(ShareHandler handler);

    [[nodiscard]] QString capabilityId() const override { return QStringLiteral("fyre.share"); }
    [[nodiscard]] QJsonObject invoke(const QString& method, const QJsonObject& payload) override;

    [[nodiscard]] static bool isSafeShareUrl(const QString& url);

private:
    ShareHandler m_handler;
};

class QtHapticsCapability final : public FyreCapabilityProvider {
public:
    using TriggerHandler = std::function<bool(const QString& style)>;

    QtHapticsCapability() = default;
    explicit QtHapticsCapability(TriggerHandler handler);

    [[nodiscard]] QString capabilityId() const override { return QStringLiteral("fyre.haptics"); }
    [[nodiscard]] QJsonObject invoke(const QString& method, const QJsonObject& payload) override;

private:
    TriggerHandler m_handler;
};

class FyreCapabilityRegistry {
public:
    [[nodiscard]] static bool isForbiddenCapabilityAlias(const QString& capabilityId);

    bool registerCapability(std::shared_ptr<FyreCapabilityProvider> provider);
    bool unregisterCapability(const QString& capabilityId);
    [[nodiscard]] bool hasCapability(const QString& capabilityId) const;
    [[nodiscard]] QStringList capabilityIds() const;

    [[nodiscard]] QString invokeJson(
        const QString& capabilityId,
        const QString& method,
        const QString& payloadJson) const;

private:
    mutable QMutex m_mutex;
    QHash<QString, std::shared_ptr<FyreCapabilityProvider>> m_providers;
};

} // namespace fyre::qt
