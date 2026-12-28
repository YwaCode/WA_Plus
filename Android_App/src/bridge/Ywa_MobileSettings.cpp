#include "Ywa_MobileSettings.h"

#include <QSettings>

namespace
{
constexpr const char* kDarkModeKey = "appearance/darkMode";
} // namespace

Ywa_MobileSettings::Ywa_MobileSettings(QObject* parent)
    : QObject(parent)
{
    QSettings settings;
    _darkMode = settings.value(QString::fromLatin1(kDarkModeKey), false).toBool();
}

void Ywa_MobileSettings::setDarkMode(bool dark)
{
    if (_darkMode == dark)
    {
        return;
    }
    _darkMode = dark;
    QSettings settings;
    settings.setValue(QString::fromLatin1(kDarkModeKey), _darkMode);
    Q_EMIT darkModeChanged();
}

QString Ywa_MobileSettings::appVersion() const
{
    return QStringLiteral("0.1.0");
}

void Ywa_MobileSettings::clearLocalData()
{
    {
        QSettings settings;
        settings.clear();
        settings.sync();
    }
    if (_darkMode)
    {
        _darkMode = false;
        Q_EMIT darkModeChanged();
    }
    Q_EMIT clearRequested();
}
