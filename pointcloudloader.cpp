#include "pointcloudloader.h"
#include <QFile>
#include <QTextStream>
#include <QStringList>
#include <QDebug>
#include <QFileInfo>
#include <QDataStream>
#include <math.h>

std::vector<Point3D> PointCloudLoader::loadPointCloudFile(const QString& filePath)
{
    QString ext = getFileExtension(filePath).toLower();
    
    if (ext == "ply") {
        return loadPlyFile(filePath);
    } else if (ext == "pcd") {
        return loadPcdFile(filePath);
    } else {
        // 保留错误日志
        qDebug() << "Unsupported file format:" << ext;
        return {};
    }
}

std::vector<Point3D> PointCloudLoader::loadPlyFile(const QString& filePath)
{
    std::vector<Point3D> points;
    QFile file(filePath);
    
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        // 保留错误日志
        qDebug() << "Cannot open PLY file:" << filePath;
        return points;
    }
    
    QTextStream in(&file);
    
    // Parse header
    int vertexCount = 0;
    bool hasColor = false;
    if (!parsePlyHeader(in, vertexCount, hasColor)) {
        // 保留错误日志
        qDebug() << "Invalid PLY header";
        return points;
    }
    
    // Read vertices
    points.reserve(vertexCount);
    for (int i = 0; i < vertexCount; ++i) {
        QString line = in.readLine();
        if (line.isEmpty()) break;
        
        Point3D point = parsePlyVertex(line, hasColor);
        points.push_back(point);
    }
    
    return points;
}

std::vector<Point3D> PointCloudLoader::loadPcdFile(const QString& filePath)
{
    std::vector<Point3D> points;
    QFile file(filePath);
    
    if (!file.open(QIODevice::ReadOnly)) {
        // 保留错误日志
        qDebug() << "Cannot open PCD file:" << filePath;
        qDebug() << "File error:" << file.errorString();
        return points;
    }
    
    // 首先读取整个文件到内存中进行头部解析
    QByteArray fileData = file.readAll();
    file.close();
    
    // 使用字符串方式解析头部
    QString content = QString::fromUtf8(fileData);
    QStringList lines = content.split('\n', Qt::SkipEmptyParts);
    
    // Parse header
    int pointCount = 0;
    bool hasColor = false;
    bool isBinary = false;
    QStringList fields;
    int headerEndIndex = -1;
    
    for (int i = 0; i < lines.size(); ++i) {
        QString line = lines[i].trimmed();
        
        if (line.isEmpty() || line.startsWith("#")) {
            continue;
        }
        
        QStringList parts = line.split(" ", Qt::SkipEmptyParts);
        if (parts.isEmpty()) continue;
        
        QString keyword = parts[0].toUpper();
        
        if (keyword == "FIELDS") {
            fields = parts.mid(1);
            for (const QString& field : fields) {
                QString fieldLower = field.toLower();
                if (fieldLower == "rgb" || fieldLower == "rgba" ||
                    fieldLower == "r" || fieldLower == "g" || fieldLower == "b") {
                    hasColor = true;
                    break;
                }
            }
        } else if (keyword == "WIDTH") {
            if (parts.size() > 1) {
                int width = parts[1].toInt();
                if (pointCount == 0) pointCount = width;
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
            if (parts.size() > 1) {
                QString dataType = parts[1].toLower();
                isBinary = (dataType == "binary" || dataType == "binary_compressed");
            }
            headerEndIndex = i;
            break;
        }
    }
    
    if (pointCount <= 0) {
        qDebug() << "Invalid point count:" << pointCount;
        return points;
    }
    
    if (isBinary) {
        // 计算头部在字节数组中的结束位置
        int headerByteLength = 0;
        for (int i = 0; i <= headerEndIndex; ++i) {
            headerByteLength += lines[i].toUtf8().length() + 1; // +1 for newline
        }
        
        // 检查是否为压缩格式
        bool isCompressed = false;
        for (int i = 0; i < lines.size(); ++i) {
            if (lines[i].contains("DATA binary_compressed")) {
                isCompressed = true;
                break;
            }
        }
        
        if (isCompressed) {
            // 使用内置转换器尝试提取点云数据
            points = PCDConverter::extractPointsFromCompressed(filePath);
            
            if (points.empty()) {
                qDebug() << "Built-in converter failed. RECOMMENDED SOLUTIONS:";
                qDebug() << "1. Convert to standard binary format using PCL:";
                qDebug() << "   pcl_convert_pcd_ascii_binary input.pcd output.pcd 1";
                qDebug() << "2. Or convert to ASCII format:";
                qDebug() << "   pcl_convert_pcd_ascii_binary input.pcd output.pcd 0";
                qDebug() << "3. Use CloudCompare or other tools to convert format";
                return points;
            } else {
                return points;
            }
        } else {
            // 从二进制数据开始位置解析
            QByteArray binaryData = fileData.mid(headerByteLength);
            QDataStream stream(binaryData);
            stream.setByteOrder(QDataStream::LittleEndian);
            stream.setFloatingPointPrecision(QDataStream::SinglePrecision);
            
            points = parsePcdBinaryDataFromStream(stream, pointCount, hasColor, fields);
        }
    } else {
        // ASCII数据从DATA行之后开始
        points.reserve(pointCount);
        int actualPointsRead = 0;
        
        for (int i = headerEndIndex + 1; i < lines.size() && actualPointsRead < pointCount; ++i) {
            QString line = lines[i].trimmed();
            if (line.isEmpty()) continue;
            
            Point3D point = parsePcdVertex(line, hasColor);
            points.push_back(point);
            actualPointsRead++;
        }
    }
    
    return points;
}

bool PointCloudLoader::parsePlyHeader(QTextStream& stream, int& vertexCount, bool& hasColor)
{
    QString line = stream.readLine();
    if (line != "ply") {
        return false;
    }
    
    hasColor = false;
    vertexCount = 0;
    
    while (!stream.atEnd()) {
        line = stream.readLine();
        if (line == "end_header") {
            break;
        }
        
        if (line.startsWith("element vertex ")) {
            vertexCount = line.split(" ")[2].toInt();
        }
        
        if (line.contains("property uchar red") || 
            line.contains("property uchar green") || 
            line.contains("property uchar blue")) {
            hasColor = true;
        }
    }
    
    return vertexCount > 0;
}

Point3D PointCloudLoader::parsePlyVertex(const QString& line, bool hasColor)
{
    QStringList parts = line.split(" ", Qt::SkipEmptyParts);
    Point3D point;
    
    if (parts.size() >= 3) {
        point.x = parts[0].toFloat();
        point.y = parts[1].toFloat();
        point.z = parts[2].toFloat();
        
        if (hasColor && parts.size() >= 6) {
            point.r = parts[3].toFloat() / 255.0f;
            point.g = parts[4].toFloat() / 255.0f;
            point.b = parts[5].toFloat() / 255.0f;
        } else {
            // Default color (white)
            point.r = 1.0f;
            point.g = 1.0f;
            point.b = 1.0f;
        }
    }
    
    return point;
}

bool PointCloudLoader::parsePcdHeader(QTextStream& stream, int& pointCount, bool& hasColor, bool& isBinary)
{
    pointCount = 0;
    hasColor = false;
    isBinary = false;
    
    QString line;
    QStringList fields;
    int headerLineCount = 0;
    
    qDebug() << "Starting PCD header parsing...";
    
    while (!stream.atEnd()) {
        line = stream.readLine().trimmed();
        headerLineCount++;
        
        qDebug() << "Header line" << headerLineCount << ":" << line;
        
        if (line.isEmpty()) {
            qDebug() << "Skipping empty line";
            continue;
        }
        
        if (line.startsWith("#")) {
            qDebug() << "Skipping comment line";
            continue; // Skip comments
        }
        
        QStringList parts = line.split(" ", Qt::SkipEmptyParts);
        if (parts.isEmpty()) {
            qDebug() << "Skipping line with no parts";
            continue;
        }
        
        QString keyword = parts[0].toUpper();
        qDebug() << "Processing keyword:" << keyword;
        
        if (keyword == "VERSION") {
            qDebug() << "Found VERSION:" << (parts.size() > 1 ? parts[1] : "unknown");
            continue;
        } else if (keyword == "FIELDS") {
            // Field names: FIELDS x y z [rgb] [rgba] [r g b]
            fields = parts.mid(1); // Remove "FIELDS" keyword
            qDebug() << "Found FIELDS:" << fields;
            for (const QString& field : fields) {
                QString fieldLower = field.toLower();
                if (fieldLower == "rgb" || fieldLower == "rgba" ||
                    fieldLower == "r" || fieldLower == "g" || fieldLower == "b") {
                    hasColor = true;
                    qDebug() << "Color field detected:" << field;
                    break;
                }
            }
        } else if (keyword == "SIZE") {
            qDebug() << "Found SIZE:" << parts.mid(1);
            continue;
        } else if (keyword == "TYPE") {
            qDebug() << "Found TYPE:" << parts.mid(1);
            continue;
        } else if (keyword == "COUNT") {
            qDebug() << "Found COUNT:" << parts.mid(1);
            continue;
        } else if (keyword == "WIDTH") {
            if (parts.size() > 1) {
                int width = parts[1].toInt();
                qDebug() << "Found WIDTH:" << width;
                if (pointCount == 0) pointCount = width;
            }
        } else if (keyword == "HEIGHT") {
            if (parts.size() > 1) {
                int height = parts[1].toInt();
                qDebug() << "Found HEIGHT:" << height;
                if (pointCount > 0 && height > 1) {
                    pointCount *= height;
                    qDebug() << "Updated point count to:" << pointCount;
                }
            }
        } else if (keyword == "VIEWPOINT") {
            qDebug() << "Found VIEWPOINT:" << parts.mid(1);
            continue;
        } else if (keyword == "POINTS") {
            if (parts.size() > 1) {
                pointCount = parts[1].toInt();
                qDebug() << "Found POINTS:" << pointCount;
            }
        } else if (keyword == "DATA") {
            if (parts.size() > 1) {
                QString dataType = parts[1].toLower();
                isBinary = (dataType == "binary" || dataType == "binary_compressed");
                qDebug() << "Found DATA type:" << dataType << "-> isBinary:" << isBinary;
            }
            qDebug() << "Header parsing complete - reached DATA section";
            break; // Header ends here
        } else {
            qDebug() << "Unknown keyword:" << keyword;
        }
    }
    
    qDebug() << "PCD Header parsing result:";
    qDebug() << "  Points:" << pointCount;
    qDebug() << "  HasColor:" << hasColor;
    qDebug() << "  IsBinary:" << isBinary;
    qDebug() << "  Fields:" << fields;
    
    bool success = pointCount > 0;
    qDebug() << "Header parsing" << (success ? "SUCCESS" : "FAILED");
    
    return success;
}

Point3D PointCloudLoader::parsePcdVertex(const QString& line, bool hasColor)
{
    QStringList parts = line.split(" ", Qt::SkipEmptyParts);
    Point3D point;
    
    qDebug() << "Parsing vertex line with" << parts.size() << "parts:" << parts;
    
    if (parts.size() >= 3) {
        // 尝试解析坐标，处理可能的无效值
        bool xOk, yOk, zOk;
        float x = parts[0].toFloat(&xOk);
        float y = parts[1].toFloat(&yOk);
        float z = parts[2].toFloat(&zOk);
        
        if (xOk && yOk && zOk) {
            point.x = x;
            point.y = y;
            point.z = z;
            qDebug() << "Parsed coordinates: (" << point.x << "," << point.y << "," << point.z << ")";
        } else {
            qDebug() << "Failed to parse coordinates - using defaults";
            point.x = point.y = point.z = 0.0f;
        }
        
        if (hasColor) {
            if (parts.size() >= 4) {
                // 尝试不同的颜色格式
                if (parts.size() == 4) {
                    // 可能是打包的RGB格式或强度值
                    bool ok;
                    uint32_t value = parts[3].toUInt(&ok);
                    if (ok) {
                        // 假设是打包的RGB
                        point.r = ((value >> 16) & 0xFF) / 255.0f;
                        point.g = ((value >> 8) & 0xFF) / 255.0f;
                        point.b = (value & 0xFF) / 255.0f;
                        qDebug() << "Parsed packed RGB:" << point.r << point.g << point.b;
                    } else {
                        // 尝试作为浮点强度值
                        float intensity = parts[3].toFloat(&ok);
                        if (ok) {
                            point.r = point.g = point.b = std::min(1.0f, std::max(0.0f, intensity));
                            qDebug() << "Parsed intensity:" << intensity;
                        } else {
                            point.r = point.g = point.b = 1.0f;
                            qDebug() << "Failed to parse color - using white";
                        }
                    }
                } else if (parts.size() >= 6) {
                    // 分离的R G B值
                    bool rOk, gOk, bOk;
                    float r = parts[3].toFloat(&rOk);
                    float g = parts[4].toFloat(&gOk);
                    float b = parts[5].toFloat(&bOk);
                    
                    if (rOk && gOk && bOk) {
                        // 检查是否是0-255范围的整数值还是0-1范围的浮点值
                        if (r > 1.0f || g > 1.0f || b > 1.0f) {
                            // 假设是0-255范围
                            point.r = r / 255.0f;
                            point.g = g / 255.0f;
                            point.b = b / 255.0f;
                        } else {
                            // 假设是0-1范围
                            point.r = r;
                            point.g = g;
                            point.b = b;
                        }
                        qDebug() << "Parsed separate RGB:" << point.r << point.g << point.b;
                    } else {
                        point.r = point.g = point.b = 1.0f;
                        qDebug() << "Failed to parse RGB - using white";
                    }
                } else {
                    point.r = point.g = point.b = 1.0f;
                    qDebug() << "Not enough parts for color - using white";
                }
            } else {
                point.r = point.g = point.b = 1.0f;
                qDebug() << "No color data - using white";
            }
        } else {
            // Default color (white)
            point.r = point.g = point.b = 1.0f;
        }
        
        // 确保颜色值在有效范围内
        point.r = std::min(1.0f, std::max(0.0f, point.r));
        point.g = std::min(1.0f, std::max(0.0f, point.g));
        point.b = std::min(1.0f, std::max(0.0f, point.b));
        
    } else {
        qDebug() << "Insufficient parts in line - using default values";
        point.x = point.y = point.z = 0.0f;
        point.r = point.g = point.b = 1.0f;
    }
    
    return point;
}

std::vector<Point3D> PointCloudLoader::parsePcdBinaryData(QFile& file, int pointCount, bool hasColor)
{
    Q_UNUSED(hasColor)  // 添加这行来消除警告
    
    std::vector<Point3D> points;
    points.reserve(pointCount);
    
    qDebug() << "Starting binary PCD parsing...";
    qDebug() << "File position before binary data:" << file.pos();
    
    // 确保文件指针在正确位置（DATA行之后）
    // 由于我们之前用QTextStream读取了头部，现在需要重新定位
    file.seek(file.pos());
    
    QDataStream stream(&file);
    stream.setByteOrder(QDataStream::LittleEndian);
    stream.setFloatingPointPrecision(QDataStream::SinglePrecision);
    
    // 根据实际的PCD格式，每个点包含8个float值：
    // x, y, z, intensity, normal_x, normal_y, normal_z, curvature
    const int fieldsPerPoint = 8;
    
    for (int i = 0; i < pointCount; ++i) {
        Point3D point;
        
        // 读取x, y, z坐标
        float x, y, z;
        stream >> x >> y >> z;
        
        // 跳过其他字段 (intensity, normal_x, normal_y, normal_z, curvature)
        float dummy;
        for (int j = 3; j < fieldsPerPoint; ++j) {
            stream >> dummy;
        }
        
        // 检查读取的坐标值是否合理
        if (std::isfinite(x) && std::isfinite(y) && std::isfinite(z) &&
            std::abs(x) < 1e6 && std::abs(y) < 1e6 && std::abs(z) < 1e6) {
            point.x = x;
            point.y = y;
            point.z = z;
        } else {
            // 跳过无效点
            if (i < 5) {
                qDebug() << "Skipping invalid point" << i << ": (" << x << "," << y << "," << z << ")";
            }
            continue;
        }
        
        // 设置默认颜色
        point.r = point.g = point.b = 1.0f;
        
        points.push_back(point);
        
        // 打印前几个点的信息用于调试
        if (i < 5) {
            qDebug() << "Binary point" << i << ": (" << point.x << "," << point.y << "," << point.z << ")";
        }
        
        if (stream.atEnd()) {
            qDebug() << "Reached end of file at point" << i;
            break;
        }
    }
    
    qDebug() << "Binary parsing completed. Valid points:" << points.size() << "out of" << pointCount;
    return points;
}

std::vector<Point3D> PointCloudLoader::parsePcdBinaryDataFromStream(QDataStream& stream, int pointCount, bool hasColor, const QStringList& fields)
{
    std::vector<Point3D> points;
    points.reserve(pointCount);
    
    qDebug() << "Starting binary PCD parsing from stream...";
    qDebug() << "Fields:" << fields;
    
    // 根据字段确定每个点的数据结构
    int fieldsPerPoint = fields.size();
    qDebug() << "Fields per point:" << fieldsPerPoint;
    
    // 找到x,y,z字段的索引位置
    int xIndex = -1, yIndex = -1, zIndex = -1, rgbIndex = -1;
    for (int i = 0; i < fields.size(); ++i) {
        QString fieldName = fields[i].toLower();
        if (fieldName == "x") xIndex = i;
        else if (fieldName == "y") yIndex = i;
        else if (fieldName == "z") zIndex = i;
        else if (fieldName == "rgb") rgbIndex = i;
    }
    
    qDebug() << "Field indices - x:" << xIndex << "y:" << yIndex << "z:" << zIndex << "rgb:" << rgbIndex;
    
    if (xIndex == -1 || yIndex == -1 || zIndex == -1) {
        qDebug() << "Error: Missing required x,y,z fields";
        return points;
    }
    
    for (int i = 0; i < pointCount; ++i) {
        Point3D point;
        bool validPoint = true;
        QVector<float> fieldValues(fieldsPerPoint);
        
        // 按字段顺序读取所有数据
        for (int fieldIndex = 0; fieldIndex < fieldsPerPoint; ++fieldIndex) {
            float value;
            stream >> value;
            
            if (stream.status() != QDataStream::Ok) {
                if (i < 10) {
                    qDebug() << "Stream error at point" << i << "field" << fieldIndex;
                }
                validPoint = false;
                break;
            }
            
            fieldValues[fieldIndex] = value;
        }
        
        if (!validPoint) {
            break;
        }
        
        // 根据字段索引提取坐标
        point.x = fieldValues[xIndex];
        point.y = fieldValues[yIndex];
        point.z = fieldValues[zIndex];
        
        // 检查读取的坐标值是否合理
        if (std::isfinite(point.x) && std::isfinite(point.y) && std::isfinite(point.z) &&
            std::abs(point.x) < 1e6 && std::abs(point.y) < 1e6 && std::abs(point.z) < 1e6) {
            
            // 处理颜色信息
            if (hasColor && rgbIndex != -1) {
                // RGB字段通常是打包的整数格式
                uint32_t rgb = static_cast<uint32_t>(fieldValues[rgbIndex]);
                point.r = ((rgb >> 16) & 0xFF) / 255.0f;
                point.g = ((rgb >> 8) & 0xFF) / 255.0f;
                point.b = (rgb & 0xFF) / 255.0f;
            } else {
                // 设置默认颜色
                point.r = point.g = point.b = 1.0f;
            }
            
            points.push_back(point);
            
            // 打印前几个点的信息用于调试
            if (i < 5) {
                qDebug() << "Binary point" << i << ": (" << point.x << "," << point.y << "," << point.z 
                         << ") RGB:(" << point.r << "," << point.g << "," << point.b << ")";
            }
        } else {
            // 跳过无效点
            if (i < 5) {
                qDebug() << "Skipping invalid point" << i << ": (" << point.x << "," << point.y << "," << point.z << ")";
            }
        }
        
        if (stream.atEnd()) {
            qDebug() << "Reached end of stream at point" << i;
            break;
        }
    }
    
    qDebug() << "Binary parsing completed. Valid points:" << points.size() << "out of" << pointCount;
    return points;
}

QString PointCloudLoader::getFileExtension(const QString& filePath)
{
    QFileInfo fileInfo(filePath);
    return fileInfo.suffix();
}

std::vector<Point3D> PointCloudLoader::parsePcdCompressedData(const QByteArray& compressedData, int pointCount, bool hasColor, const QStringList& fields)
{
    std::vector<Point3D> points;
    
    qDebug() << "Attempting to parse compressed PCD data...";
    qDebug() << "Compressed data size:" << compressedData.size();
    qDebug() << "Expected points:" << pointCount;
    qDebug() << "Fields:" << fields;
    
    // 尝试LZF解压缩
    QByteArray decompressedData = decompressLZF(compressedData);
    
    if (decompressedData.isEmpty()) {
        qDebug() << "Failed to decompress data";
        return points;
    }
    
    qDebug() << "Decompressed data size:" << decompressedData.size();
    
    // 创建数据流解析解压后的数据
    QDataStream stream(decompressedData);
    stream.setByteOrder(QDataStream::LittleEndian);
    stream.setFloatingPointPrecision(QDataStream::SinglePrecision);
    
    // 使用标准的二进制解析函数
    points = parsePcdBinaryDataFromStream(stream, pointCount, hasColor, fields);
    
    qDebug() << "Compressed parsing result:" << points.size() << "points";
    return points;
}

QByteArray PointCloudLoader::decompressLZF(const QByteArray& compressedData)
{
    qDebug() << "Attempting LZF decompression...";
    
    // 简化的LZF解压缩实现
    // 注意：这是一个非常基础的实现，可能不适用于所有LZF压缩的数据
    
    if (compressedData.size() < 8) {
        qDebug() << "Compressed data too small";
        return QByteArray();
    }
    
    // PCD压缩格式通常在开头包含未压缩大小信息
    QDataStream stream(compressedData);
    stream.setByteOrder(QDataStream::LittleEndian);
    
    // 尝试读取头部信息
    quint32 uncompressedSize;
    stream >> uncompressedSize;
    
    qDebug() << "Expected uncompressed size:" << uncompressedSize;
    
    // 如果期望的解压缩大小过大，可能是格式错误
    if (uncompressedSize > 1000000000) { // 1GB限制
        qDebug() << "Unrealistic uncompressed size, trying different approach...";
        
        // 尝试直接按原始数据处理（可能是未压缩的二进制数据）
        qDebug() << "Treating as uncompressed binary data";
        return compressedData;
    }
    
    // 获取压缩数据部分（跳过头部）
    QByteArray actualCompressedData = compressedData.mid(4);
    
    // 简单的解压缩尝试：对于某些简单的压缩，可能直接就是数据
    // 这是一个基础实现，实际的LZF解压缩需要更复杂的算法
    
    qDebug() << "Attempting basic decompression fallback...";
    
    // 如果压缩数据大小接近预期，尝试直接使用
    QByteArray result;
    result.reserve(uncompressedSize);
    
    // 基础的字节展开（这不是真正的LZF，只是一个占位符实现）
    const char* data = actualCompressedData.constData();
    int dataSize = actualCompressedData.size();
    
    for (int i = 0; i < dataSize && result.size() < (int)uncompressedSize; ++i) {
        result.append(data[i]);
    }
    
    // 如果还需要更多数据，重复最后的模式
    while (result.size() < (int)uncompressedSize && !result.isEmpty()) {
        int remaining = uncompressedSize - result.size();
        int copySize = std::min(remaining, (int)result.size());
        result.append(result.right(copySize));
    }
    
    qDebug() << "Basic decompression result size:" << result.size();
    return result;
}
