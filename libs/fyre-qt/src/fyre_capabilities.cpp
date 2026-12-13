#include "fyre/qt/fyre_capabilities.h"

#include <QClipboard>
#include <QCoreApplication>
#include <QDesktopServices>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QMutexLocker>
#include <QUrl>

#ifdef FYRE_HAS_QT_WIDGETS
#include <QApplication>
#include <QFileDialog>
#endif

namespace fyre::qt {

namespace {

QJsonObject errorResponse(const QString& code, const QString& message) {
    return QJsonObject{
        {QStringLiteral("ok"), false},
        {QStringLiteral("error"), code},
        {QStringLiteral("message"), message},
    };
}

} // namespace

QtClipboardCapability::QtClipboardCapability(ReadHandler reader, WriteHandler writer)
    : m_reader(std::move(reader))
    , m_writer(std::move(writer)) {}

QJsonObject QtClipboardCapability::invoke(const QString& method, const QJsonObject& payload) {
    if (method == QLatin1StringView("readText")) {
        QString text;
        if (m_reader) {
            text = m_reader();
        } else if (QClipboard* cb = QGuiApplication::clipboard()) {
            text = cb->text();
        }
        return QJsonObject{
            {QStringLiteral("ok"), true},
            {QStringLiteral("text"), text},
        };
    }
    if (method == QLatin1StringView("writeText")) {
        const QString text = payload.value(QStringLiteral("text")).toString();
        if (m_writer) {
            m_writer(text);
        } else if (QClipboard* cb = QGuiApplication::clipboard()) {
            cb->setText(text);
        }
        return QJsonObject{{QStringLiteral("ok"), true}};
    }
    if (method == QLatin1StringView("clear")) {
        if (m_writer) {
            m_writer(QString{});
        } else if (QClipboard* cb = QGuiApplication::clipboard()) {
            cb->clear();
        }
        return QJsonObject{{QStringLiteral("ok"), true}};
    }
    return errorResponse(QStringLiteral("UNSUPPORTED_METHOD"),
        QStringLiteral("Unknown clipboard method '%1'.").arg(method));
}

QtFilePickerCapability::QtFilePickerCapability(PickHandler pickHandler, SaveHandler saveHandler)
    : m_pickHandler(std::move(pickHandler))
    , m_saveHandler(std::move(saveHandler)) {}

QJsonObject QtFilePickerCapability::invoke(const QString& method, const QJsonObject& payload) {
    if (method == QLatin1StringView("pickFile") || method == QLatin1StringView("pickFiles")) {
        QStringList paths;
        if (m_pickHandler) {
            paths = m_pickHandler(payload);
        } else {
#ifdef FYRE_HAS_QT_WIDGETS
            if (qobject_cast<QApplication*>(QCoreApplication::instance()) != nullptr) {
                const QString title = payload.value(QStringLiteral("title")).toString(QStringLiteral("Select File"));
                const QString filter = payload.value(QStringLiteral("filter")).toString();
                if (method == QLatin1StringView("pickFiles")) {
                    paths = QFileDialog::getOpenFileNames(nullptr, title, QString(), filter);
                } else {
                    const QString single = QFileDialog::getOpenFileName(nullptr, title, QString(), filter);
                    if (!single.isEmpty()) {
                        paths.append(single);
                    }
                }
            }
#endif
        }
        QJsonArray arr;
        for (const QString& p : paths) {
            arr.append(p);
        }
        return QJsonObject{
            {QStringLiteral("ok"), true},
            {QStringLiteral("cancelled"), paths.isEmpty()},
            {QStringLiteral("paths"), arr},
            {QStringLiteral("path"), paths.isEmpty() ? QString{} : paths.first()},
        };
    }

    if (method == QLatin1StringView("saveFile")) {
        QString chosen;
        if (m_saveHandler) {
            chosen = m_saveHandler(payload);
        } else {
#ifdef FYRE_HAS_QT_WIDGETS
            if (qobject_cast<QApplication*>(QCoreApplication::instance()) != nullptr) {
                const QString title = payload.value(QStringLiteral("title")).toString(QStringLiteral("Save File"));
                const QString filter = payload.value(QStringLiteral("filter")).toString();
                chosen = QFileDialog::getSaveFileName(nullptr, title, QString(), filter);
            }
#endif
        }
        return QJsonObject{
            {QStringLiteral("ok"), true},
            {QStringLiteral("cancelled"), chosen.isEmpty()},
            {QStringLiteral("path"), chosen},
        };
    }

    return errorResponse(QStringLiteral("UNSUPPORTED_METHOD"),
        QStringLiteral("Unknown filePicker method '%1'.").arg(method));
}

QtShareCapability::QtShareCapability(ShareHandler handler)
    : m_handler(std::move(handler)) {}

bool QtShareCapability::isSafeShareUrl(const QString& url) {
    if (url.trimmed().isEmpty()) {
        return true;
    }
    const QUrl parsed(url.trimmed());
    if (!parsed.isValid()) {
        return false;
    }
    const QString scheme = parsed.scheme().toLower();
    return scheme == QLatin1StringView("https")
        || scheme == QLatin1StringView("http")
        || scheme == QLatin1StringView("mailto");
}

QJsonObject QtShareCapability::invoke(const QString& method, const QJsonObject& payload) {
    if (method == QLatin1StringView("share") || method == QLatin1StringView("openUrl")) {
        const QString title = payload.value(QStringLiteral("title")).toString();
        const QString text = payload.value(QStringLiteral("text")).toString();
        const QString url = payload.value(QStringLiteral("url")).toString().trimmed();

        if (!url.isEmpty() && !isSafeShareUrl(url)) {
            return errorResponse(QStringLiteral("UNSAFE_URL"),
                QStringLiteral("Refused to share unsafe URL scheme: '%1'.").arg(url));
        }

        bool shared = false;
        if (m_handler) {
            shared = m_handler(title, text, url);
        } else if (!url.isEmpty()) {
            shared = QDesktopServices::openUrl(QUrl(url));
        } else if (QClipboard* cb = QGuiApplication::clipboard()) {
            cb->setText(text.isEmpty() ? title : text);
            shared = true;
        }
        return QJsonObject{
            {QStringLiteral("ok"), shared},
            {QStringLiteral("shared"), shared},
        };
    }

    return errorResponse(QStringLiteral("UNSUPPORTED_METHOD"),
        QStringLiteral("Unknown share method '%1'.").arg(method));
}

void FyreCapabilityRegistry::registerCapability(std::shared_ptr<FyreCapabilityProvider> provider) {
    if (!provider) {
        return;
    }
    const QString id = provider->capabilityId().trimmed();
    if (id.isEmpty()) {
        return;
    }
    QMutexLocker locker(&m_mutex);
    m_providers.insert(id, std::move(provider));
}

bool FyreCapabilityRegistry::unregisterCapability(const QString& capabilityId) {
    QMutexLocker locker(&m_mutex);
    return m_providers.remove(capabilityId.trimmed()) > 0;
}

bool FyreCapabilityRegistry::hasCapability(const QString& capabilityId) const {
    QMutexLocker locker(&m_mutex);
    return m_providers.contains(capabilityId.trimmed());
}

QStringList FyreCapabilityRegistry::capabilityIds() const {
    QMutexLocker locker(&m_mutex);
    QStringList ids = m_providers.keys();
    ids.sort(Qt::CaseSensitive);
    return ids;
}

QString FyreCapabilityRegistry::invokeJson(
    const QString& capabilityId,
    const QString& method,
    const QString& payloadJson) const {
    std::shared_ptr<FyreCapabilityProvider> provider;
    {
        QMutexLocker locker(&m_mutex);
        provider = m_providers.value(capabilityId.trimmed());
    }
    if (!provider) {
        const QJsonObject err = errorResponse(
            QStringLiteral("UNKNOWN_CAPABILITY"),
            QStringLiteral("Capability '%1' is not registered.").arg(capabilityId));
        return QString::fromUtf8(QJsonDocument(err).toJson(QJsonDocument::Compact));
    }

    QJsonObject payload;
    if (!payloadJson.trimmed().isEmpty()) {
        QJsonParseError parseErr{};
        const QJsonDocument doc = QJsonDocument::fromJson(payloadJson.toUtf8(), &parseErr);
        if (parseErr.error != QJsonParseError::NoError || !doc.isObject()) {
            const QJsonObject err = errorResponse(
                QStringLiteral("INVALID_JSON"),
                QStringLiteral("Capability payload is not a valid JSON object: %1").arg(parseErr.errorString()));
            return QString::fromUtf8(QJsonDocument(err).toJson(QJsonDocument::Compact));
        }
        payload = doc.object();
    }

    const QJsonObject resp = provider->invoke(method, payload);
    return QString::fromUtf8(QJsonDocument(resp).toJson(QJsonDocument::Compact));
}

} // namespace fyre::qt
