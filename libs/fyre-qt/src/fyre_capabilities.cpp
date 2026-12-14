#include "fyre/qt/fyre_capabilities.h"
#include "fyre/qt/fyre_qt_types.h"

#include <fyre/bridge/url_sanitizer.hpp>

#include <QClipboard>
#include <QCoreApplication>
#include <QDesktopServices>
#include <QFileInfo>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QMetaObject>
#include <QMimeDatabase>
#include <QMutexLocker>
#include <QSet>
#include <QThread>
#include <QUrl>

#ifdef FYRE_HAS_QT_WIDGETS
#include <QApplication>
#include <QFileDialog>
#endif

namespace fyre::qt {

namespace {

QJsonObject errorResponse(const QString& code, const QString& message) {
    return QJsonObject{
        {QStringLiteral("error"), code},
        {QStringLiteral("message"), message},
    };
}

template <typename Fn>
auto runOnGuiThread(Fn&& fn) -> decltype(fn()) {
    QCoreApplication* app = QCoreApplication::instance();
    if (!app || QThread::currentThread() == app->thread()) {
        return fn();
    }
    using Ret = decltype(fn());
    if constexpr (std::is_void_v<Ret>) {
        QMetaObject::invokeMethod(app, std::forward<Fn>(fn), Qt::BlockingQueuedConnection);
    } else {
        Ret result{};
        QMetaObject::invokeMethod(
            app,
            [&result, fn = std::forward<Fn>(fn)]() mutable { result = fn(); },
            Qt::BlockingQueuedConnection);
        return result;
    }
}

QString acceptArrayToQtFilter(const QJsonArray& accept) {
    if (accept.isEmpty()) {
        return {};
    }
    QStringList patterns;
    for (const QJsonValue& v : accept) {
        const QString item = v.toString().trimmed();
        if (item.isEmpty()) {
            continue;
        }
        if (item.startsWith(QLatin1Char('.'))) {
            patterns.append(QStringLiteral("*") + item);
        } else if (item == QLatin1StringView("image/*")) {
            patterns.append(QStringLiteral("*.png *.jpg *.jpeg *.webp *.gif *.bmp"));
        } else if (item == QLatin1StringView("text/*")) {
            patterns.append(QStringLiteral("*.txt *.md *.json *.vml *.vss"));
        } else if (item == QLatin1StringView("application/pdf")) {
            patterns.append(QStringLiteral("*.pdf"));
        } else {
            patterns.append(QStringLiteral("*"));
        }
    }
    if (patterns.isEmpty()) {
        return {};
    }
    return QStringLiteral("Allowed Files (%1)").arg(patterns.join(QLatin1Char(' ')));
}

} // namespace

QtClipboardCapability::QtClipboardCapability(ReadHandler reader, WriteHandler writer)
    : m_reader(std::move(reader))
    , m_writer(std::move(writer)) {}

QJsonObject QtClipboardCapability::invoke(const QString& method, const QJsonObject& payload) {
    if (method == QLatin1StringView("read")) {
        std::optional<QString> text;
        if (m_reader) {
            text = m_reader();
        } else {
            text = runOnGuiThread([]() -> std::optional<QString> {
                if (QClipboard* cb = QGuiApplication::clipboard()) {
                    return cb->text();
                }
                return std::nullopt;
            });
        }
        return QJsonObject{
            {QStringLiteral("text"), text.has_value() ? QJsonValue(*text) : QJsonValue(QJsonValue::Null)},
        };
    }

    if (method == QLatin1StringView("write")) {
        const QJsonValue val = payload.value(QStringLiteral("text"));
        if (!val.isString()) {
            return errorResponse(
                QStringLiteral("INVALID_PAYLOAD"),
                QStringLiteral("fyre.clipboard.write requires a string 'text' property."));
        }
        const QString text = val.toString();
        bool ok = false;
        if (m_writer) {
            ok = m_writer(text);
        } else {
            ok = runOnGuiThread([&text]() -> bool {
                if (QClipboard* cb = QGuiApplication::clipboard()) {
                    cb->setText(text);
                    return true;
                }
                return false;
            });
        }
        return QJsonObject{{QStringLiteral("ok"), ok}};
    }

    return errorResponse(
        QStringLiteral("UNSUPPORTED_METHOD"),
        QStringLiteral("Unknown clipboard method '%1'.").arg(method));
}

QtFilePickerCapability::QtFilePickerCapability(PickHandler pickHandler)
    : m_pickHandler(std::move(pickHandler)) {}

QJsonObject QtFilePickerCapability::invoke(const QString& method, const QJsonObject& payload) {
    static const QSet<QString> kForbiddenMethods = {
        QStringLiteral("list"),
        QStringLiteral("listDirectory"),
        QStringLiteral("readdir"),
        QStringLiteral("scan"),
    };
    if (kForbiddenMethods.contains(method)) {
        return errorResponse(
            QStringLiteral("FORBIDDEN_METHOD"),
            QStringLiteral("Arbitrary directory listing method '%1' is forbidden; user-initiated pick() only.")
                .arg(method));
    }

    if (method == QLatin1StringView("pick")) {
        if (payload.contains(QStringLiteral("accept")) && !payload.value(QStringLiteral("accept")).isArray()) {
            return errorResponse(
                QStringLiteral("INVALID_PAYLOAD"),
                QStringLiteral("fyre.filePicker.pick 'accept' must be an array of strings."));
        }
        if (payload.contains(QStringLiteral("multiple")) && !payload.value(QStringLiteral("multiple")).isBool()) {
            return errorResponse(
                QStringLiteral("INVALID_PAYLOAD"),
                QStringLiteral("fyre.filePicker.pick 'multiple' must be a boolean."));
        }

        std::vector<PickedFileInfo> files;
        if (m_pickHandler) {
            files = m_pickHandler(payload);
        } else {
#ifdef FYRE_HAS_QT_WIDGETS
            const bool multiple = payload.value(QStringLiteral("multiple")).toBool(false);
            const QString filter = acceptArrayToQtFilter(payload.value(QStringLiteral("accept")).toArray());
            const QStringList paths = runOnGuiThread([multiple, &filter]() -> QStringList {
                if (qobject_cast<QApplication*>(QCoreApplication::instance()) == nullptr) {
                    return {};
                }
                if (multiple) {
                    return QFileDialog::getOpenFileNames(
                        nullptr, QStringLiteral("Select Files"), QString(), filter);
                }
                const QString single = QFileDialog::getOpenFileName(
                    nullptr, QStringLiteral("Select File"), QString(), filter);
                return single.isEmpty() ? QStringList{} : QStringList{single};
            });
            QMimeDatabase mimeDb;
            for (const QString& path : paths) {
                const QFileInfo fi(path);
                PickedFileInfo info;
                info.name = fi.fileName();
                info.uri = QUrl::fromLocalFile(fi.absoluteFilePath()).toString();
                info.mimeType = mimeDb.mimeTypeForFile(fi).name();
                info.size = fi.exists() ? fi.size() : -1;
                files.push_back(std::move(info));
            }
#endif
        }

        QJsonArray arr;
        for (const auto& f : files) {
            QJsonObject entry{
                {QStringLiteral("name"), f.name},
                {QStringLiteral("uri"), f.uri},
            };
            if (!f.mimeType.isEmpty()) {
                entry.insert(QStringLiteral("mimeType"), f.mimeType);
            }
            if (f.size >= 0) {
                entry.insert(QStringLiteral("size"), static_cast<double>(f.size));
            }
            arr.append(entry);
        }

        return QJsonObject{
            {QStringLiteral("files"), arr},
            {QStringLiteral("cancelled"), files.empty()},
        };
    }

    return errorResponse(
        QStringLiteral("UNSUPPORTED_METHOD"),
        QStringLiteral("Unknown filePicker method '%1'.").arg(method));
}

QtShareCapability::QtShareCapability(ShareHandler handler)
    : m_handler(std::move(handler)) {}

bool QtShareCapability::isSafeShareUrl(const QString& url) {
    if (url.trimmed().isEmpty()) {
        return true;
    }
    return fyre::bridge::sanitizeUrl(toStdString(url), fyre::bridge::UrlContext::Share).has_value();
}

QJsonObject QtShareCapability::invoke(const QString& method, const QJsonObject& payload) {
    if (method != QLatin1StringView("share")) {
        return errorResponse(
            QStringLiteral("UNSUPPORTED_METHOD"),
            QStringLiteral("Unknown share method '%1'.").arg(method));
    }

    const QString title = payload.value(QStringLiteral("title")).toString();
    const QString text = payload.value(QStringLiteral("text")).toString();
    const QString rawUrl = payload.value(QStringLiteral("url")).toString();

    QString sanitizedUrl;
    if (!rawUrl.trimmed().isEmpty()) {
        const auto safe = fyre::bridge::sanitizeUrl(toStdString(rawUrl), fyre::bridge::UrlContext::Share);
        if (!safe.has_value()) {
            return errorResponse(
                QStringLiteral("UNSAFE_URL"),
                QStringLiteral("Refused to share unsafe URL '%1' (only http:// and https:// are allowed).")
                    .arg(rawUrl));
        }
        sanitizedUrl = toQString(*safe);
    }

    bool shared = false;
    if (m_handler) {
        shared = m_handler(title, text, sanitizedUrl);
    } else if (!sanitizedUrl.isEmpty()) {
        shared = runOnGuiThread([&sanitizedUrl]() -> bool {
            return QDesktopServices::openUrl(QUrl(sanitizedUrl));
        });
    } else if (!text.isEmpty() || !title.isEmpty()) {
        const QString shareText = text.isEmpty() ? title : text;
        shared = runOnGuiThread([&shareText]() -> bool {
            if (QClipboard* cb = QGuiApplication::clipboard()) {
                cb->setText(shareText);
                return true;
            }
            return false;
        });
    }

    return QJsonObject{
        {QStringLiteral("shared"), shared},
        {QStringLiteral("cancelled"), !shared},
    };
}

QtHapticsCapability::QtHapticsCapability(TriggerHandler handler)
    : m_handler(std::move(handler)) {}

QJsonObject QtHapticsCapability::invoke(const QString& method, const QJsonObject& payload) {
    if (method != QLatin1StringView("trigger")) {
        return errorResponse(
            QStringLiteral("UNSUPPORTED_METHOD"),
            QStringLiteral("Unknown haptics method '%1'.").arg(method));
    }

    static const QSet<QString> kAllowedStyles = {
        QStringLiteral("light"),
        QStringLiteral("medium"),
        QStringLiteral("heavy"),
        QStringLiteral("selection"),
        QStringLiteral("success"),
        QStringLiteral("warning"),
        QStringLiteral("error"),
    };

    const QJsonValue styleVal = payload.value(QStringLiteral("style"));
    if (!styleVal.isString() || !kAllowedStyles.contains(styleVal.toString())) {
        return errorResponse(
            QStringLiteral("INVALID_STYLE"),
            QStringLiteral("fyre.haptics.trigger requires 'style' in light|medium|heavy|selection|success|warning|error."));
    }

    const bool ok = m_handler ? m_handler(styleVal.toString()) : false;
    return QJsonObject{{QStringLiteral("ok"), ok}};
}

bool FyreCapabilityRegistry::isForbiddenCapabilityAlias(const QString& capabilityId) {
    static const QSet<QString> kForbiddenAliases = {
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
    return kForbiddenAliases.contains(capabilityId.trimmed());
}

bool FyreCapabilityRegistry::registerCapability(std::shared_ptr<FyreCapabilityProvider> provider) {
    if (!provider) {
        return false;
    }
    const QString id = provider->capabilityId().trimmed();
    if (id.isEmpty() || isForbiddenCapabilityAlias(id)) {
        return false;
    }
    QMutexLocker locker(&m_mutex);
    m_providers.insert(id, std::move(provider));
    return true;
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
    const QString trimmedId = capabilityId.trimmed();
    if (isForbiddenCapabilityAlias(trimmedId)) {
        const QJsonObject err = errorResponse(
            QStringLiteral("FORBIDDEN_CAPABILITY_ALIAS"),
            QStringLiteral("Capability ID '%1' is a forbidden non-canonical alias.").arg(trimmedId));
        return QString::fromUtf8(QJsonDocument(err).toJson(QJsonDocument::Compact));
    }

    std::shared_ptr<FyreCapabilityProvider> provider;
    {
        QMutexLocker locker(&m_mutex);
        provider = m_providers.value(trimmedId);
    }
    if (!provider) {
        const QJsonObject err = errorResponse(
            QStringLiteral("UNKNOWN_CAPABILITY"),
            QStringLiteral("Capability '%1' is not registered.").arg(trimmedId));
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
