#pragma once

#include "fyre/bridge/types.h"

#include <QByteArray>
#include <QHash>
#include <QString>
#include <QStringList>
#include <QVector>

namespace fyre::qt {

class FyreFontRegistry {
public:
    FyreFontRegistry() = default;
    ~FyreFontRegistry();

    FyreFontRegistry(const FyreFontRegistry&) = delete;
    FyreFontRegistry& operator=(const FyreFontRegistry&) = delete;

    bool registerFontBytes(const QString& familyAlias, const QByteArray& fontBytes);
    bool registerFontFile(const QString& familyAlias, const QString& filePath);
    bool registerFamilyAlias(const QString& familyAlias, const QString& targetSystemFamily);
    bool registerFromDescriptor(const fyre::bridge::FontFaceDescriptor& descriptor);

    [[nodiscard]] bool isLoaded(const QString& family) const;
    [[nodiscard]] QString resolveFamily(const QString& requestedFamily) const;
    [[nodiscard]] QStringList loadedFamilies() const;
    [[nodiscard]] int loadedCount() const { return static_cast<int>(m_aliasToActualFamily.size()); }

    void clearRemoteFonts();

private:
    QHash<QString, QString> m_aliasToActualFamily;
    QVector<int> m_applicationFontIds;
};

} // namespace fyre::qt
