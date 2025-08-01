#ifndef PCDCONVERTER_H
#define PCDCONVERTER_H

#include <QString>
#include <QFile>
#include <QTextStream>
#include <QDebug>
#include <vector>
#include "point3d.h"

class PCDConverter
{
public:
    // 将压缩的PCD文件转换为ASCII格式
    static bool convertCompressedToAscii(const QString& inputFile, const QString& outputFile);
    
    // 将压缩的PCD文件转换为标准二进制格式
    static bool convertCompressedToBinary(const QString& inputFile, const QString& outputFile);
    
    // 从压缩PCD中提取基本点数据（使用简化解压缩）
    static std::vector<Point3D> extractPointsFromCompressed(const QString& filePath);

private:
    // 解析PCD头部信息
    static bool parseHeader(const QStringList& lines, int& pointCount, QStringList& fields, 
                          QStringList& sizes, QStringList& types, int& headerEndIndex);
    
    // 写入标准PCD头部
    static void writeStandardHeader(QTextStream& stream, int pointCount, bool hasColor);
    
    // 基础字节解压缩（简化版本）
    static QByteArray basicDecompress(const QByteArray& compressedData, int expectedSize);
};

#endif // PCDCONVERTER_H