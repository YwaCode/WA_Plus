#include "Ywa_DatasetCrypto.h"

#include <QByteArray>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QPair>
#include <QRegularExpression>
#include <QVector>

#include "Ywa_ConfigManager.h"

namespace
{
const char kMagic[4] = {'Y', 'W', 'A', '1'};
constexpr int kHeaderSize = 8;
// 内置密钥（十六进制），仅供本软件专属 .ywa 数据集格式使用
const char kKeyHex[] = "6f3a1c9d84b7e2055ac3f0198d6e4b72c1a9f03d";

QByteArray archiveKey()
{
    return QByteArray::fromHex(kKeyHex);
}

void appendU32(QByteArray& out, quint32 value)
{
    out.append(static_cast<char>(value & 0xff));
    out.append(static_cast<char>((value >> 8) & 0xff));
    out.append(static_cast<char>((value >> 16) & 0xff));
    out.append(static_cast<char>((value >> 24) & 0xff));
}

bool readU32(const QByteArray& data, int& pos, quint32& value)
{
    if (pos < 0 || pos + 4 > data.size())
    {
        return false;
    }
    const auto byteAt = [&data](int i) {
        return static_cast<quint32>(static_cast<unsigned char>(data.at(i)));
    };
    value = byteAt(pos) | (byteAt(pos + 1) << 8) | (byteAt(pos + 2) << 16) | (byteAt(pos + 3) << 24);
    pos += 4;
    return true;
}

// RC4 流加密（加密 / 解密同一操作）
void rc4Crypt(QByteArray& data, const QByteArray& key)
{
    if (key.isEmpty() || data.isEmpty())
    {
        return;
    }
    unsigned char s[256];
    for (int i = 0; i < 256; ++i)
    {
        s[i] = static_cast<unsigned char>(i);
    }
    int j = 0;
    for (int i = 0; i < 256; ++i)
    {
        j = (j + s[i] + static_cast<unsigned char>(key.at(i % key.size()))) & 0xff;
        const unsigned char tmp = s[i];
        s[i] = s[j];
        s[j] = tmp;
    }
    int i = 0;
    j = 0;
    for (int k = 0; k < data.size(); ++k)
    {
        i = (i + 1) & 0xff;
        j = (j + s[i]) & 0xff;
        const unsigned char tmp = s[i];
        s[i] = s[j];
        s[j] = tmp;
        const unsigned char keyByte = s[(s[i] + s[j]) & 0xff];
        data[k] = static_cast<char>(static_cast<unsigned char>(data.at(k)) ^ keyByte);
    }
}

void collectFiles(const QDir& root, const QString& relDir, QVector<QPair<QString, QString>>& files)
{
    const QString currentPath = relDir.isEmpty() ? root.absolutePath() : root.filePath(relDir);
    const QFileInfoList entries = QDir(currentPath).entryInfoList(
        QDir::Dirs | QDir::Files | QDir::NoDotAndDotDot, QDir::DirsFirst | QDir::Name);
    for (const QFileInfo& info : entries)
    {
        const QString rel = relDir.isEmpty() ? info.fileName() : relDir + QLatin1Char('/') + info.fileName();
        if (info.isDir())
        {
            collectFiles(root, rel, files);
        }
        else if (info.isFile())
        {
            files.append(qMakePair(rel, info.absoluteFilePath()));
        }
    }
}

void setError(QString* errorMessage, const QString& text)
{
    if (errorMessage)
    {
        *errorMessage = text;
    }
}
} // namespace

bool Ywa_DatasetCrypto::isYwaFile(const QString& path)
{
    return path.endsWith(QStringLiteral(".ywa"), Qt::CaseInsensitive);
}

bool Ywa_DatasetCrypto::packEncrypted(const QString& srcDir, const QString& outFile, QString* errorMessage)
{
    const QDir root(srcDir);
    if (!root.exists())
    {
        setError(errorMessage, QStringLiteral("数据集源目录不存在：%1").arg(QDir::toNativeSeparators(srcDir)));
        return false;
    }
    QVector<QPair<QString, QString>> files;
    collectFiles(root, QString(), files);
    if (files.isEmpty())
    {
        setError(errorMessage, QStringLiteral("数据集目录为空，无法生成加密数据集"));
        return false;
    }

    // 未加密的包内容：条目数 + 每个文件（相对路径 + 文件内容）
    QByteArray plain;
    appendU32(plain, static_cast<quint32>(files.size()));
    for (const QPair<QString, QString>& item : files)
    {
        QFile file(item.second);
        if (!file.open(QIODevice::ReadOnly))
        {
            setError(errorMessage, QStringLiteral("无法读取文件：%1").arg(QDir::toNativeSeparators(item.second)));
            return false;
        }
        const QByteArray data = file.readAll();
        file.close();
        const QByteArray relUtf8 = item.first.toUtf8();
        appendU32(plain, static_cast<quint32>(relUtf8.size()));
        plain.append(relUtf8);
        appendU32(plain, static_cast<quint32>(data.size()));
        plain.append(data);
        if (plain.size() > 0x70000000)
        {
            setError(errorMessage, QStringLiteral("数据集过大（超过 1.7GB），暂不支持打包为单个 .ywa 文件"));
            return false;
        }
    }

    QByteArray encrypted = plain;
    rc4Crypt(encrypted, archiveKey());

    QFile out(outFile);
    if (!out.open(QIODevice::WriteOnly | QIODevice::Truncate))
    {
        setError(errorMessage, QStringLiteral("无法写入文件：%1").arg(QDir::toNativeSeparators(outFile)));
        return false;
    }
    QByteArray header(kMagic, 4);
    appendU32(header, static_cast<quint32>(plain.size()));
    out.write(header);
    out.write(encrypted);
    out.close();
    return true;
}

bool Ywa_DatasetCrypto::isValidArchive(const QString& ywaFile, QString* errorMessage)
{
    QFile file(ywaFile);
    if (!file.open(QIODevice::ReadOnly))
    {
        setError(errorMessage, QStringLiteral("无法打开文件：%1").arg(QDir::toNativeSeparators(ywaFile)));
        return false;
    }
    const QByteArray header = file.read(kHeaderSize);
    const qint64 fileSize = file.size();
    file.close();
    if (header.size() < kHeaderSize || header.left(4) != QByteArray(kMagic, 4))
    {
        setError(errorMessage, QStringLiteral("不是有效的 .ywa 加密数据集文件"));
        return false;
    }
    quint32 plainSize = 0;
    int pos = 4;
    if (!readU32(header, pos, plainSize) || fileSize - kHeaderSize != static_cast<qint64>(plainSize))
    {
        setError(errorMessage, QStringLiteral(".ywa 数据集文件不完整或已损坏"));
        return false;
    }
    return true;
}

bool Ywa_DatasetCrypto::unpack(const QString& ywaFile, const QString& outDir, QString* errorMessage)
{
    QFile in(ywaFile);
    if (!in.open(QIODevice::ReadOnly))
    {
        setError(errorMessage, QStringLiteral("无法打开文件：%1").arg(QDir::toNativeSeparators(ywaFile)));
        return false;
    }
    const QByteArray all = in.readAll();
    in.close();
    if (all.size() < kHeaderSize || all.left(4) != QByteArray(kMagic, 4))
    {
        setError(errorMessage, QStringLiteral("不是有效的 .ywa 加密数据集文件"));
        return false;
    }
    quint32 plainSize = 0;
    int allPos = 4;
    if (!readU32(all, allPos, plainSize) || all.size() - kHeaderSize != static_cast<int>(plainSize))
    {
        setError(errorMessage, QStringLiteral(".ywa 数据集文件不完整或已损坏"));
        return false;
    }

    QByteArray plain = all.mid(kHeaderSize);
    rc4Crypt(plain, archiveKey());

    int pos = 0;
    quint32 count = 0;
    if (!readU32(plain, pos, count) || count == 0 || count > 2000000)
    {
        setError(errorMessage, QStringLiteral("数据集内容损坏，无法解析"));
        return false;
    }

    // 先清理并重建输出目录，避免旧文件残留
    if (QDir(outDir).exists())
    {
        QDir(outDir).removeRecursively();
    }
    if (!QDir().mkpath(outDir))
    {
        setError(errorMessage, QStringLiteral("无法创建解包目录：%1").arg(QDir::toNativeSeparators(outDir)));
        return false;
    }

    const QString outDirAbs = QDir(outDir).absolutePath();
    const QString outDirPosix = QDir::fromNativeSeparators(outDirAbs);
    bool hasYaml = false;
    for (quint32 i = 0; i < count; ++i)
    {
        quint32 pathLen = 0;
        quint32 dataLen = 0;
        if (!readU32(plain, pos, pathLen) || pathLen == 0 || pathLen > 65535
            || pos + static_cast<int>(pathLen) > plain.size())
        {
            setError(errorMessage, QStringLiteral("数据集内容损坏（路径数据异常）"));
            return false;
        }
        const QString relPath = QString::fromUtf8(plain.constData() + pos, static_cast<int>(pathLen));
        pos += static_cast<int>(pathLen);
        if (!readU32(plain, pos, dataLen) || pos + static_cast<int>(dataLen) > plain.size())
        {
            setError(errorMessage, QStringLiteral("数据集内容损坏（文件数据异常）"));
            return false;
        }
        const QByteArray data = plain.mid(pos, static_cast<int>(dataLen));
        pos += static_cast<int>(dataLen);

        const QString cleanRel = QDir::cleanPath(relPath);
        if (cleanRel.isEmpty() || cleanRel.startsWith(QStringLiteral("..")) || QDir::isAbsolutePath(cleanRel))
        {
            continue;
        }
        const QString fullPath = QDir(outDirAbs).filePath(cleanRel);
        QDir().mkpath(QFileInfo(fullPath).absolutePath());

        QByteArray writeData = data;
        if (cleanRel.compare(QStringLiteral("data.yaml"), Qt::CaseInsensitive) == 0)
        {
            // 重写 data.yaml 的 path 指向解包目录，训练时可直接使用
            QString yamlText = QString::fromUtf8(data);
            QStringList lines = yamlText.split(QLatin1Char('\n'));
            bool replaced = false;
            for (QString& line : lines)
            {
                if (line.trimmed().startsWith(QStringLiteral("path:"), Qt::CaseInsensitive))
                {
                    const QString suffix = line.endsWith(QLatin1Char('\r')) ? QStringLiteral("\r") : QString();
                    line = QStringLiteral("path: %1%2").arg(outDirPosix, suffix);
                    replaced = true;
                    break;
                }
            }
            if (!replaced)
            {
                lines.prepend(QStringLiteral("path: %1").arg(outDirPosix));
            }
            yamlText = lines.join(QLatin1Char('\n'));
            writeData = yamlText.toUtf8();
            hasYaml = true;
        }

        QFile outFile(fullPath);
        if (!outFile.open(QIODevice::WriteOnly | QIODevice::Truncate))
        {
            setError(errorMessage, QStringLiteral("无法写入解包文件：%1").arg(QDir::toNativeSeparators(fullPath)));
            return false;
        }
        outFile.write(writeData);
        outFile.close();
    }

    if (!hasYaml)
    {
        setError(errorMessage, QStringLiteral(".ywa 数据集中缺少 data.yaml"));
        return false;
    }
    return true;
}

QString Ywa_DatasetCrypto::unpackToVisionDir(const QString& ywaFile, QString* errorMessage)
{
    if (!isYwaFile(ywaFile) || !QFileInfo::exists(ywaFile))
    {
        setError(errorMessage, QStringLiteral("找不到 .ywa 数据集文件：%1").arg(QDir::toNativeSeparators(ywaFile)));
        return {};
    }
    QString base = QFileInfo(ywaFile).completeBaseName();
    base.remove(QRegularExpression(QStringLiteral("[\\\\/:*?\"<>|\\s]+")));
    if (base.isEmpty())
    {
        base = QStringLiteral("dataset");
    }
    const QString outDir = QDir(Ywa_ConfigManager::instance()->visionDir())
                               .filePath(QStringLiteral("unpacked/") + base);
    if (!unpack(ywaFile, outDir, errorMessage))
    {
        return {};
    }
    return QDir(outDir).filePath(QStringLiteral("data.yaml"));
}
