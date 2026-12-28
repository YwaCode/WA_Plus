#include "Ywa_FileAssociation.h"

#include <QCoreApplication>
#include <QDir>
#include <QString>

#include <string>

#if defined(Q_OS_WIN)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <shlobj.h>
#include <shellapi.h>
#if defined(_MSC_VER)
#pragma comment(lib, "advapi32.lib")
#pragma comment(lib, "shell32.lib")
#endif
#endif

namespace
{
#if defined(Q_OS_WIN)
// 写入 HKCU\Software\Classes\<subKey> 的默认值（字符串）
bool setRegistryDefaultValue(const wchar_t* subKey, const QString& value)
{
    HKEY key = nullptr;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, subKey, 0, nullptr, REG_OPTION_NON_VOLATILE,
                        KEY_SET_VALUE, nullptr, &key, nullptr) != ERROR_SUCCESS)
    {
        return false;
    }
    const std::wstring data = value.toStdWString();
    const LONG result = RegSetValueExW(key, nullptr, 0, REG_SZ,
                                       reinterpret_cast<const BYTE*>(data.c_str()),
                                       static_cast<DWORD>((data.size() + 1) * sizeof(wchar_t)));
    RegCloseKey(key);
    return result == ERROR_SUCCESS;
}
#endif
} // namespace

/**
 * @brief 为 .yb / .ywa 文件注册图标关联
 * @details 关联图标使用程序自身 exe 内嵌的 WA.ico（Logo.rc），
 *          写完注册表后通知资源管理器刷新文件关联图标；全部写入当前用户，不需要管理员权限
 */
void Ywa_FileAssociation::registerFileIcons()
{
#if defined(Q_OS_WIN)
    const QString exePath = QDir::toNativeSeparators(QCoreApplication::applicationFilePath());
    if (exePath.isEmpty())
    {
        return;
    }
    // DefaultIcon 指向 exe 第 0 号图标（即 Logo.rc 中的 WA.ico）
    const QString iconValue = QStringLiteral("\"%1\",0").arg(exePath);

    // .yb：YWA 调试配置文件
    setRegistryDefaultValue(L"Software\\Classes\\.yb", QStringLiteral("Ywa.DebugConfig"));
    setRegistryDefaultValue(L"Software\\Classes\\Ywa.DebugConfig", QStringLiteral("YWA 调试配置文件"));
    setRegistryDefaultValue(L"Software\\Classes\\Ywa.DebugConfig\\DefaultIcon", iconValue);

    // .ywa：YWA 加密数据集
    setRegistryDefaultValue(L"Software\\Classes\\.ywa", QStringLiteral("Ywa.Dataset"));
    setRegistryDefaultValue(L"Software\\Classes\\Ywa.Dataset", QStringLiteral("YWA 加密数据集"));
    setRegistryDefaultValue(L"Software\\Classes\\Ywa.Dataset\\DefaultIcon", iconValue);

    // 通知资源管理器立即刷新文件关联图标
    SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, nullptr, nullptr);
#endif
}
