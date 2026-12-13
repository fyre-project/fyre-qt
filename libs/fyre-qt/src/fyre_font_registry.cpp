#include "fyre/qt/fyre_font_registry.h"

#include <QFile>
#include <QFontDatabase>
#include <QUrl>

namespace fyre::qt {

FyreFontRegistry::~FyreFontRegistry() {
    clearRemoteFonts();
}

bool FyreFontRegistry::registerFontBytes(const QString& familyAlias, const QByteArray& fontBytes) {
    const QString alias = familyAlias.trimmed();
    if (alias.isEmpty() || fontBytes.isEmpty()) {
        return false;
    }

    const int fontId = QFontDatabase::addApplicationFontFromData(fontBytes);
    if (fontId < 0) {
        return false;
    }

    const QStringList families = QFontDatabase::applicationFontFamilies(fontId);
    if (families.isEmpty()) {
        QFontDatabase::removeApplicationFont(fontId);
        return false;
    }

    m_applicationFontIds.append(fontId);
    m_aliasToActualFamily.insert(alias, families.first());
    return true;
}

bool FyreFontRegistry::registerFontFile(const QString& familyAlias, const QString& filePath) {
    QString normalizedPath = filePath;
    if (normalizedPath.startsWith(QLatin1StringView("file://"), Qt::CaseInsensitive)) {
        normalizedPath = QUrl(normalizedPath).toLocalFile();
    }
    QFile file(normalizedPath);
    if (!file.open(QIODevice::ReadOnly)) {
        return false;
    }
    return registerFontBytes(familyAlias, file.readAll());
}

bool FyreFontRegistry::registerFamilyAlias(const QString& familyAlias, const QString& targetSystemFamily) {
    const QString alias = familyAlias.trimmed();
    const QString target = targetSystemFamily.trimmed();
    if (alias.isEmpty() || target.isEmpty()) {
        return false;
    }
    m_aliasToActualFamily.insert(alias, target);
    return true;
}

bool FyreFontRegistry::registerFromDescriptor(const fyre::bridge::FontFaceDescriptor& descriptor) {
    const QString family = descriptor.family.trimmed();
    const QString src = descriptor.src.trimmed();
    if (family.isEmpty()) {
        return false;
    }
    if (isLoaded(family)) {
        return true;
    }

    if (src.startsWith(QLatin1StringView("data:"), Qt::CaseInsensitive)) {
        const qsizetype base64Marker = src.indexOf(QLatin1StringView(";base64,"), 0, Qt::CaseInsensitive);
        if (base64Marker > 0) {
            const QByteArray decoded = QByteArray::fromBase64(src.mid(base64Marker + 8).toLatin1());
            return registerFontBytes(family, decoded);
        }
    }

    if (src.startsWith(QLatin1StringView("file://"), Qt::CaseInsensitive)
        || src.startsWith(u'/')
        || src.startsWith(QLatin1StringView(":/"))) {
        if (registerFontFile(family, src)) {
            return true;
        }
    }

    // Offline-safe deterministic alias resolution for bundled/showcase FontFace declarations.
    if (src.startsWith(QLatin1StringView("system://"), Qt::CaseInsensitive)) {
        return registerFamilyAlias(family, src.mid(9));
    }
    if (family.contains(QLatin1StringView("Mono"), Qt::CaseInsensitive)
        || family.contains(QLatin1StringView("Code"), Qt::CaseInsensitive)) {
        return registerFamilyAlias(family, QFontDatabase::systemFont(QFontDatabase::FixedFont).family());
    }
    if (family.contains(QLatin1StringView("Serif"), Qt::CaseInsensitive)
        || family.contains(QLatin1StringView("Editorial"), Qt::CaseInsensitive)) {
        return registerFamilyAlias(family, QStringLiteral("Georgia"));
    }

    return registerFamilyAlias(family, QFontDatabase::systemFont(QFontDatabase::GeneralFont).family());
}

bool FyreFontRegistry::isLoaded(const QString& family) const {
    return m_aliasToActualFamily.contains(family.trimmed());
}

QString FyreFontRegistry::resolveFamily(const QString& requestedFamily) const {
    const QString trimmed = requestedFamily.trimmed();
    if (const auto it = m_aliasToActualFamily.constFind(trimmed); it != m_aliasToActualFamily.cend()) {
        return it.value();
    }
    return trimmed;
}

QStringList FyreFontRegistry::loadedFamilies() const {
    QStringList out = m_aliasToActualFamily.keys();
    out.sort(Qt::CaseInsensitive);
    return out;
}

void FyreFontRegistry::clearRemoteFonts() {
    for (int id : m_applicationFontIds) {
        QFontDatabase::removeApplicationFont(id);
    }
    m_applicationFontIds.clear();
    m_aliasToActualFamily.clear();
}

} // namespace fyre::qt
