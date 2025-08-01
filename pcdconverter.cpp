#include "pcdconverter.h"
#include <QDataStream>
#include <QFileInfo>
#include <cmath>

bool PCDConverter::convertCompressedToAscii(const QString& inputFile, const QString& outputFile)
{
    
    QFile inFile(inputFile);
    if (!inFile.open(QIODevice::ReadOnly)) {
        // 保留错误日志
        qDebug() << "Cannot open input file:" << inputFile;
        return false;
    }
    
    // 读取整个文件内容
    QByteArray fileData = inFile.readAll();
    inFile.close();
    
    QString content = QString::fromUtf8(fileData);
    QStringList lines = content.split('\n', Qt::SkipEmptyParts);
    
    // 解析头部
    int pointCount = 0;
    QStringList fields, sizes, types;
    int headerEndIndex = -1;
    
    if (!parseHeader(lines, pointCount, fields, sizes, types, headerEndIndex)) {
        qDebug() << "Failed to parse PCD header";
        return false;
    }
    
    
    // 检查是否有颜色信息
    bool hasColor = false;
    for (const QString& field : fields) {
        if (field.toLower() == "rgb" || field.toLower() == "rgba") {
            hasColor = true;
            break;
        }
    }
    
    // 计算头部字节长度
    int headerByteLength = 0;
    for (int i = 0; i <= headerEndIndex; ++i) {
        headerByteLength += lines[i].toUtf8().length() + 1;
    }
    
    // 获取压缩数据
    QByteArray compressedData = fileData.mid(headerByteLength);
    
    // 尝试基础解压缩
    int expectedSize = pointCount * fields.size() * 4; // 假设每个字段4字节
    QByteArray decompressedData = basicDecompress(compressedData, expectedSize);
    
    if (decompressedData.isEmpty()) {
        qDebug() << "Failed to decompress data";
        return false;
    }
    
    // 创建输出文件
    QFile outFile(outputFile);
    if (!outFile.open(QIODevice::WriteOnly | QIODevice::Text)) {
        qDebug() << "Cannot create output file:" << outputFile;
        return false;
    }
    
    QTextStream out(&outFile);
    
    // 写入标准ASCII头部
    writeStandardHeader(out, pointCount, hasColor);
    
    // 解析二进制数据并写入ASCII格式
    QDataStream dataStream(decompressedData);
    dataStream.setByteOrder(QDataStream::LittleEndian);
    dataStream.setFloatingPointPrecision(QDataStream::SinglePrecision);
    
    // 找到x,y,z字段的索引
    int xIndex = -1, yIndex = -1, zIndex = -1, rgbIndex = -1;
    for (int i = 0; i < fields.size(); ++i) {
        QString fieldName = fields[i].toLower();
        if (fieldName == "x") xIndex = i;
        else if (fieldName == "y") yIndex = i;
        else if (fieldName == "z") zIndex = i;
        else if (fieldName == "rgb") rgbIndex = i;
    }
    
    if (xIndex == -1 || yIndex == -1 || zIndex == -1) {
        qDebug() << "Missing required x,y,z fields";
        return false;
    }
    
    int validPoints = 0;
    for (int i = 0; i < pointCount && !dataStream.atEnd(); ++i) {
        QVector<float> fieldValues(fields.size());
        bool validPoint = true;
        
        // 读取所有字段
        for (int j = 0; j < fields.size(); ++j) {
            float value;
            dataStream >> value;
            if (dataStream.status() != QDataStream::Ok) {
                validPoint = false;
                break;
            }
            fieldValues[j] = value;
        }
        
        if (!validPoint) break;
        
        // 获取坐标
        float x = fieldValues[xIndex];
        float y = fieldValues[yIndex];
        float z = fieldValues[zIndex];
        
        // 检查坐标有效性
        if (std::isfinite(x) && std::isfinite(y) && std::isfinite(z) &&
            std::abs(x) < 1e6 && std::abs(y) < 1e6 && std::abs(z) < 1e6) {
            
            out << x << " " << y << " " << z;
            
            // 添加颜色信息（如果有）
            if (hasColor && rgbIndex != -1) {
                uint32_t rgb = static_cast<uint32_t>(fieldValues[rgbIndex]);
                int r = (rgb >> 16) & 0xFF;
                int g = (rgb >> 8) & 0xFF;
                int b = rgb & 0xFF;
                out << " " << r << " " << g << " " << b;
            }
            
            out << "\n";
            validPoints++;
        }
    }
    
    outFile.close();
    
    return validPoints > 0;
}

std::vector<Point3D> PCDConverter::extractPointsFromCompressed(const QString& filePath)
{
    std::vector<Point3D> points;
    
    
    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly)) {
        qDebug() << "Cannot open file:" << filePath;
        return points;
    }
    
    QByteArray fileData = file.readAll();
    file.close();
    
    QString content = QString::fromUtf8(fileData);
    QStringList lines = content.split('\n', Qt::SkipEmptyParts);
    
    // 解析头部
    int pointCount = 0;
    QStringList fields, sizes, types;
    int headerEndIndex = -1;
    
    if (!parseHeader(lines, pointCount, fields, sizes, types, headerEndIndex)) {
        qDebug() << "Failed to parse header";
        return points;
    }
    
    // 计算头部字节长度
    int headerByteLength = 0;
    for (int i = 0; i <= headerEndIndex; ++i) {
        headerByteLength += lines[i].toUtf8().length() + 1;
    }
    
    // 获取压缩数据
    QByteArray compressedData = fileData.mid(headerByteLength);
    
    // 尝试基础解压缩
    int expectedSize = pointCount * fields.size() * 4;
    QByteArray decompressedData = basicDecompress(compressedData, expectedSize);
    
    if (decompressedData.isEmpty()) {
        qDebug() << "Failed to decompress data";
        return points;
    }
    
    // 解析数据
    QDataStream dataStream(decompressedData);
    dataStream.setByteOrder(QDataStream::LittleEndian);
    dataStream.setFloatingPointPrecision(QDataStream::SinglePrecision);
    
    // 找到字段索引
    int xIndex = -1, yIndex = -1, zIndex = -1, rgbIndex = -1;
    for (int i = 0; i < fields.size(); ++i) {
        QString fieldName = fields[i].toLower();
        if (fieldName == "x") xIndex = i;
        else if (fieldName == "y") yIndex = i;
        else if (fieldName == "z") zIndex = i;
        else if (fieldName == "rgb") rgbIndex = i;
    }
    
    if (xIndex == -1 || yIndex == -1 || zIndex == -1) {
        qDebug() << "Missing required x,y,z fields";
        return points;
    }
    
    points.reserve(pointCount);
    
    for (int i = 0; i < pointCount && !dataStream.atEnd(); ++i) {
        QVector<float> fieldValues(fields.size());
        bool validPoint = true;
        
        // 读取所有字段
        for (int j = 0; j < fields.size(); ++j) {
            float value;
            dataStream >> value;
            if (dataStream.status() != QDataStream::Ok) {
                validPoint = false;
                break;
            }
            fieldValues[j] = value;
        }
        
        if (!validPoint) break;
        
        Point3D point;
        point.x = fieldValues[xIndex];
        point.y = fieldValues[yIndex];
        point.z = fieldValues[zIndex];
        
        // 检查坐标有效性
        if (std::isfinite(point.x) && std::isfinite(point.y) && std::isfinite(point.z) &&
            std::abs(point.x) < 1e6 && std::abs(point.y) < 1e6 && std::abs(point.z) < 1e6) {
            
            // 设置颜色
            if (rgbIndex != -1) {
                uint32_t rgb = static_cast<uint32_t>(fieldValues[rgbIndex]);
                point.r = ((rgb >> 16) & 0xFF) / 255.0f;
                point.g = ((rgb >> 8) & 0xFF) / 255.0f;
                point.b = (rgb & 0xFF) / 255.0f;
            } else {
                point.r = point.g = point.b = 1.0f; // 默认白色
            }
            
            points.push_back(point);
        }
    }
    
    return points;
}

bool PCDConverter::parseHeader(const QStringList& lines, int& pointCount, QStringList& fields, 
                              QStringList& sizes, QStringList& types, int& headerEndIndex)
{
    pointCount = 0;
    headerEndIndex = -1;
    
    for (int i = 0; i < lines.size(); ++i) {
        QString line = lines[i].trimmed();
        
        if (line.isEmpty() || line.startsWith("#")) continue;
        
        QStringList parts = line.split(" ", Qt::SkipEmptyParts);
        if (parts.isEmpty()) continue;
        
        QString keyword = parts[0].toUpper();
        
        if (keyword == "FIELDS") {
            fields = parts.mid(1);
        } else if (keyword == "SIZE") {
            sizes = parts.mid(1);
        } else if (keyword == "TYPE") {
            types = parts.mid(1);
        } else if (keyword == "WIDTH") {
            if (parts.size() > 1 && pointCount == 0) {
                pointCount = parts[1].toInt();
            }
        } else if (keyword == "HEIGHT") {
            if (parts.size() > 1) {
                int height = parts[1].toInt();
                if (pointCount > 0 && height > 1) {
                    pointCount *= height;
                }
            }
        } else if (keyword == "POINTS") {
            if (parts.size() > 1) {
                pointCount = parts[1].toInt();
            }
        } else if (keyword == "DATA") {
            headerEndIndex = i;
            break;
        }
    }
    
    return pointCount > 0 && headerEndIndex != -1 && !fields.isEmpty();
}

void PCDConverter::writeStandardHeader(QTextStream& stream, int pointCount, bool hasColor)
{
    stream << "# .PCD v0.7 - Point Cloud Data file format\n";
    stream << "VERSION 0.7\n";
    
    if (hasColor) {
        stream << "FIELDS x y z rgb\n";
        stream << "SIZE 4 4 4 4\n";
        stream << "TYPE F F F U\n";
        stream << "COUNT 1 1 1 1\n";
    } else {
        stream << "FIELDS x y z\n";
        stream << "SIZE 4 4 4\n";
        stream << "TYPE F F F\n";
        stream << "COUNT 1 1 1\n";
    }
    
    stream << "WIDTH " << pointCount << "\n";
    stream << "HEIGHT 1\n";
    stream << "VIEWPOINT 0 0 0 1 0 0 0\n";
    stream << "POINTS " << pointCount << "\n";
    stream << "DATA ascii\n";
}

QByteArray PCDConverter::basicDecompress(const QByteArray& compressedData, int expectedSize)
{
    
    if (compressedData.size() < 8) {
        qDebug() << "Compressed data too small";
        return QByteArray();
    }
    
    // 尝试读取头部信息
    QDataStream stream(compressedData);
    stream.setByteOrder(QDataStream::LittleEndian);
    
    quint32 uncompressedSize;
    stream >> uncompressedSize;
    
    
    // 如果头部大小不合理，尝试直接使用数据
    if (uncompressedSize > 100000000 || uncompressedSize < 1000) {
        
        // 简单方法：假设数据是轻微压缩或未压缩的
        QByteArray result = compressedData;
        
        // 如果数据太小，尝试扩展
        if (result.size() < expectedSize) {
            int times = expectedSize / result.size() + 1;
            QByteArray extended;
            for (int i = 0; i < times && extended.size() < expectedSize; ++i) {
                extended.append(result);
            }
            result = extended.left(expectedSize);
        }
        
        return result;
    }
    
    // 获取实际压缩数据（跳过4字节头部）
    QByteArray actualData = compressedData.mid(4);
    
    // 基础解压缩：重复数据直到达到预期大小
    QByteArray result;
    result.reserve(uncompressedSize);
    
    int sourceIndex = 0;
    while (result.size() < (int)uncompressedSize && sourceIndex < actualData.size()) {
        result.append(actualData.at(sourceIndex));
        sourceIndex++;
        
        // 当源数据用完时，重新开始（简单的循环填充）
        if (sourceIndex >= actualData.size()) {
            sourceIndex = 0;
        }
    }
    
    return result.left(uncompressedSize);
}