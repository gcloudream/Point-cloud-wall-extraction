#ifndef POINTCLOUDLOADER_H
#define POINTCLOUDLOADER_H

#include <QString>
#include <QTextStream>
#include <QFile>
#include <vector>
#include "point3d.h"
#include "pcdconverter.h"

class PointCloudLoader
{
public:
    // 通用加载接口，根据文件扩展名自动判断格式
    static std::vector<Point3D> loadPointCloudFile(const QString& filePath);
    
    // PLY格式加载
    static std::vector<Point3D> loadPlyFile(const QString& filePath);
    
    // PCD格式加载
    static std::vector<Point3D> loadPcdFile(const QString& filePath);

private:
    // PLY格式解析辅助函数
    static bool parsePlyHeader(QTextStream& stream, int& vertexCount, bool& hasColor);
    static Point3D parsePlyVertex(const QString& line, bool hasColor);
    
    // PCD格式解析辅助函数
    static bool parsePcdHeader(QTextStream& stream, int& pointCount, bool& hasColor, bool& isBinary);
    static Point3D parsePcdVertex(const QString& line, bool hasColor);
    static std::vector<Point3D> parsePcdBinaryData(QFile& file, int pointCount, bool hasColor);
    static std::vector<Point3D> parsePcdBinaryDataFromStream(QDataStream& stream, int pointCount, bool hasColor, const QStringList& fields);
    
    // 压缩数据处理
    static QByteArray decompressLZF(const QByteArray& compressedData);
    static std::vector<Point3D> parsePcdCompressedData(const QByteArray& compressedData, int pointCount, bool hasColor, const QStringList& fields);
    
    // 通用辅助函数
    static QString getFileExtension(const QString& filePath);
};

#endif // POINTCLOUDLOADER_H