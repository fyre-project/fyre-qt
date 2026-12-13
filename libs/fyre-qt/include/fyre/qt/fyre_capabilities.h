#pragma once

#include <QHash>
#include <QJsonObject>
#include <QMutex>
#include <QString>
#include <QStringList>

#include <functional>
#include <memory>

namespace fyre::qt {

class FyreCapabilityProvider {
public:
    virtual ~FyreCapabilityProvider() = default;

    [[nodiscard]] virtual QString capabilityId() const = 0;
    [[nodiscard]] virtual QJsonObject invoke(const QString& method, const QJsonObject& payload) = 0;
};

class QtClipboardCapability final : public FyreCapabilityProvider {
public:
    using ReadHandler = std::function<QString()>;
    using WriteHandler = std::function<void(const QString&)>;

    QtClipboardCapability() = default;
    QtClipboardCapability(ReadHandler reader, WriteHandler writer);

    [[nodiscard]] QString capabilityId() const override { return QStringLiteral("fyre.clipboard"); }
    [[nodiscard]] QJsonObject invoke(const QString& method, const QJsonObject& payload) override;

private:
    ReadHandler m_reader;
    WriteHandler m_writer;
};

class QtFilePickerCapability final : public FyreCapabilityProvider {
public:
    using PickHandler = std::function<QStringList(const QJsonObject& options)>;
    using SaveHandler = std::function<QString(const QJsonObject& options)>;

    QtFilePickerCapability() = default;
    QtFilePickerCapability(PickHandler pickHandler, SaveHandler saveHandler = {});

    [[nodiscard]] QString capabilityId() const override { return QStringLiteral("fyre.filePicker"); }
    [[nodiscard]] QJsonObject invoke(const QString& method, const QJsonObject& payload) override;

private:
    PickHandler m_pickHandler;
    SaveHandler m_saveHandler;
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

class FyreCapabilityRegistry {
public:
    void registerCapability(std::shared_ptr<FyreCapabilityProvider> provider);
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
