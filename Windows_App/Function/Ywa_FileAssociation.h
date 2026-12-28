#ifndef YWA_FILEASSOCIATION_H
#define YWA_FILEASSOCIATION_H

/**
 * @brief Windows 文件关联辅助类
 * @details 为软件生成的 .yb（调试配置）与 .ywa（加密数据集）注册文件图标关联：
 *          在 HKCU\Software\Classes 下写入扩展名、ProgID 与 DefaultIcon，
 *          图标指向程序 exe 内嵌图标（Logo.rc 已设置为 WA.ico），无需管理员权限。
 */
class Ywa_FileAssociation
{
public:
    // 注册 .yb / .ywa 文件图标（程序每次启动调用一次即可，程序位置变化后会自动更新路径）
    static void registerFileIcons();
};

#endif // YWA_FILEASSOCIATION_H
