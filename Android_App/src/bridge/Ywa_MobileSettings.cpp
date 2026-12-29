#include "Ywa_MobileSettings.h"

#include <QClipboard>
#include <QFile>
#include <QGuiApplication>
#include <QHash>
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

QString Ywa_MobileSettings::manualCode(const QString& key) const
{
    // 白名单映射：仅允许读取手册内置的 Ywa 协议例程资源，避免任意资源路径读取
    static const QHash<QString, QString> kManualFiles{
        {QStringLiteral("rx_controls"),  QStringLiteral(":/manual/Ywa_ProtocolRxControls.c")},
        {QStringLiteral("rx_gamepad"),   QStringLiteral(":/manual/Ywa_ProtocolRxGamepad.c")},
        {QStringLiteral("rx_full"),      QStringLiteral(":/manual/Ywa_ProtocolRxFull.c")},
        {QStringLiteral("tx_firewater"), QStringLiteral(":/manual/Ywa_ProtocolTxFireWater.c")},
        {QStringLiteral("tx_keyvalue"),  QStringLiteral(":/manual/Ywa_ProtocolTxKeyValue.c")},
        {QStringLiteral("tx_full"),      QStringLiteral(":/manual/Ywa_ProtocolTxFull.c")},
    };
    const QString path = kManualFiles.value(key);
    if (path.isEmpty())
    {
        return {};
    }
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
    {
        return {};
    }
    return QString::fromUtf8(file.readAll());
}

bool Ywa_MobileSettings::copyText(const QString& text)
{
    QClipboard* clipboard = QGuiApplication::clipboard();
    if (clipboard == nullptr || text.isEmpty())
    {
        return false;
    }
    clipboard->setText(text, QClipboard::Clipboard);
    return true;
}
