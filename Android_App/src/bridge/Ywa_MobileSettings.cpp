#include "Ywa_MobileSettings.h"

#include <QFile>
#include <QHash>
#include <QSettings>

#ifdef Q_OS_ANDROID
#include <QJniObject>
#include <QtCore/qcoreapplication_platform.h>
#else
#include <QClipboard>
#include <QGuiApplication>
#endif

namespace
{
constexpr const char* kDarkModeKey = "appearance/darkMode";
constexpr const char* kPrivacyKey = "privacy/acceptedVersion";
// 隐私政策内容版本号：政策实质更新时递增，应用内会重新弹出同意提示
// 1.1：补充剪贴板处理目的、方式、范围（仅登录后主动点击一键复制时写入，不读取不收集）等明示
constexpr const char* kPrivacyVersion = "1.1";
constexpr const char* kPrivacyPolicyUrl =
    "https://ywacode.github.io/wa-plus-privacy/";
} // namespace

Ywa_MobileSettings::Ywa_MobileSettings(QObject* parent)
    : QObject(parent)
{
    QSettings settings;
    _darkMode = settings.value(QString::fromLatin1(kDarkModeKey), false).toBool();
    _privacyAccepted = settings.value(QString::fromLatin1(kPrivacyKey), QString()).toString()
                       == QString::fromLatin1(kPrivacyVersion);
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

bool Ywa_MobileSettings::privacyAccepted() const
{
    return _privacyAccepted;
}

void Ywa_MobileSettings::setLoggedIn(bool loggedIn)
{
    if (_loggedIn == loggedIn)
    {
        return;
    }
    _loggedIn = loggedIn;
    Q_EMIT loggedInChanged();
}

QString Ywa_MobileSettings::privacyPolicyUrl() const
{
    return QString::fromLatin1(kPrivacyPolicyUrl);
}

void Ywa_MobileSettings::acceptPrivacy()
{
    QSettings settings;
    settings.setValue(QString::fromLatin1(kPrivacyKey), QString::fromLatin1(kPrivacyVersion));
    settings.sync();
    if (!_privacyAccepted)
    {
        _privacyAccepted = true;
        Q_EMIT privacyAcceptedChanged();
    }
}

QString Ywa_MobileSettings::appVersion() const
{
    // 由 CMake 的 PROJECT_VERSION 注入，与安装包 versionName 保持一致
#ifdef YWA_APP_VERSION
    return QStringLiteral(YWA_APP_VERSION);
#else
    return QStringLiteral("1.0.0");
#endif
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
    if (_privacyAccepted)
    {
        _privacyAccepted = false;
        Q_EMIT privacyAcceptedChanged();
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
        {QStringLiteral("tx_video"),     QStringLiteral(":/manual/Ywa_ProtocolTxVideo.c")},
        {QStringLiteral("tx_audio"),     QStringLiteral(":/manual/Ywa_ProtocolTxAudio.c")},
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
    // 同意隐私政策前不执行任何剪贴板交互；同时一键复制与登录状态绑定，未登录不允许复制
    if (!_privacyAccepted || !_loggedIn || text.isEmpty())
    {
        return false;
    }

#ifdef Q_OS_ANDROID
    // 仅写入系统剪贴板：直接调用 ClipboardManager.setPrimaryClip(ClipData.newPlainText(...))。
    // 不使用 QClipboard / QtClipboardManager，避免触发 getPrimaryClip 等剪贴板读取行为。
    const QJniObject context = QNativeInterface::QAndroidApplication::context();
    if (!context.isValid())
    {
        return false;
    }
    const QJniObject clipboard = context.callObjectMethod(
        "getSystemService", "(Ljava/lang/String;)Ljava/lang/Object;",
        QJniObject::fromString(QStringLiteral("clipboard")).object<jstring>());
    if (!clipboard.isValid())
    {
        return false;
    }
    const QJniObject clip = QJniObject::callStaticObjectMethod(
        "android/content/ClipData", "newPlainText",
        "(Ljava/lang/CharSequence;Ljava/lang/CharSequence;)Landroid/content/ClipData;",
        QJniObject::fromString(QStringLiteral("WA+")).object<jstring>(),
        QJniObject::fromString(text).object<jstring>());
    if (!clip.isValid())
    {
        return false;
    }
    clipboard.callMethod<void>("setPrimaryClip", "(Landroid/content/ClipData;)V", clip.object<jobject>());
    return true;
#else
    // 桌面冒烟测试下的等价写入（不参与 Android 构建）
    QClipboard* clipboard = QGuiApplication::clipboard();
    if (clipboard == nullptr)
    {
        return false;
    }
    clipboard->setText(text, QClipboard::Clipboard);
    return true;
#endif
}
