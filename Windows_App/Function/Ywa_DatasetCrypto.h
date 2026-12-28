#ifndef YWA_DATASETCRYPTO_H
#define YWA_DATASETCRYPTO_H

#include <QString>

/**
 * @brief .ywa 加密数据集文件读写（本软件专属格式）
 * @details 把通用 YOLO 数据集目录（images/train、labels/train、data.yaml 等所有文件）打包后加密写成单个 .ywa 文件；
 *          导入 / 训练时校验并解密解包到视觉模型目录的 unpacked/<名称> 下（并重写 data.yaml 的 path），
 *          解包后即为通用 YOLO 数据集目录，可交给训练流程使用。
 */
class Ywa_DatasetCrypto
{
public:
    // 是否为 .ywa 文件路径（按后缀判断）
    static bool isYwaFile(const QString& path);

    // 把 srcDir 整个文件夹打包并加密写入 outFile（.ywa）
    static bool packEncrypted(const QString& srcDir, const QString& outFile, QString* errorMessage = nullptr);

    // 解密 .ywa 并解包到 outDir（会先清空 outDir），data.yaml 的 path 重写为 outDir
    static bool unpack(const QString& ywaFile, const QString& outDir, QString* errorMessage = nullptr);

    // 轻量校验 .ywa 文件头与长度（不整包解密）
    static bool isValidArchive(const QString& ywaFile, QString* errorMessage = nullptr);

    // 解密解包到视觉模型目录 unpacked/<文件名>，返回解包后的 data.yaml 绝对路径；失败返回空
    static QString unpackToVisionDir(const QString& ywaFile, QString* errorMessage = nullptr);
};

#endif // YWA_DATASETCRYPTO_H
