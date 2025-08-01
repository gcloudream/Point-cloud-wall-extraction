#include "buildingextractor.h"
#include <algorithm>
#include <cmath>
#include <random>
#include <chrono>
#include <set>
#include <QDebug>

BuildingExtractor::BuildingExtractor()
    : m_groundThreshold(0.3)
    , m_wallThickness(0.2)
    , m_wallHeight(3.0)
    , m_searchRadius(2.0)
    , m_gridResolution(0.1)
    , m_processedPointsCount(0)
    , m_extractedWallsCount(0)
    , m_processingTime(0.0)
{
}

BuildingOutline BuildingExtractor::extractBuilding(const std::vector<Point3D>& pointCloud,
                                                  const std::vector<AnnotationPoint>& points,
                                                  const std::vector<AnnotationLine>& lines)
{
    auto startTime = std::chrono::high_resolution_clock::now();
    
    BuildingOutline outline;
    
    // 对于大型点云，进行预处理采样
    std::vector<Point3D> workingPoints = pointCloud;
    int maxPointsForProcessing = 100000; // 限制处理点数
    
    if (pointCloud.size() > maxPointsForProcessing) {
        // 简单随机采样
        workingPoints = samplePointCloudForProcessing(pointCloud, maxPointsForProcessing);
    }
    
    // 1. 预处理点云
    std::vector<Point3D> processedPoints = preprocessPointCloud(workingPoints);
    m_processedPointsCount = static_cast<int>(processedPoints.size());
    
    // 2. 如果有用户标注，优先使用标注信息
    if (!lines.empty()) {
        qDebug() << "Using" << lines.size() << "annotation lines for wall extraction";
        // 基于标注线段提取墙面
        for (const auto& line : lines) {
            // 找到线段的起点和终点
            QVector2D startPos, endPos;
            for (const auto& point : points) {
                if (point.id == line.startPointId) {
                    startPos = point.position;
                }
                if (point.id == line.endPointId) {
                    endPos = point.position;
                }
            }
            
            if (!startPos.isNull() && !endPos.isNull()) {
                QLineF guideline(startPos.toPointF(), endPos.toPointF());
                WallSegment wall = fitWallSegment(processedPoints, guideline);
                if (wall.thickness > 0) { // 只添加有效的墙面
                    outline.walls.push_back(wall);
                    qDebug() << "Extracted wall from annotation line with thickness:" << wall.thickness;
                }
            }
        }
    } else {
        qDebug() << "No annotation lines found, attempting automatic extraction";
        // 3. 如果没有标注，使用自动提取
        if (processedPoints.size() <= 100000) {
            // 生成俯视图网格
            auto grid = generateTopViewGrid(processedPoints);
            
            // 边缘检测
            auto edgePoints = detectEdges(grid);
            qDebug() << "Detected" << edgePoints.size() << "edge points";
            
            // 线段提取
            auto extractedLines = extractLines(edgePoints);
            qDebug() << "Extracted" << extractedLines.size() << "lines";
            
            // 拟合墙面
            for (const auto& line : extractedLines) {
                WallSegment wall = fitWallSegment(processedPoints, line);
                if (wall.thickness > 0) { // 只添加有效的墙面
                    outline.walls.push_back(wall);
                    qDebug() << "Extracted wall with thickness:" << wall.thickness;
                }
            }
        } else {
            // 对于大型点云且无标注的情况，进行降采样后自动提取
            qDebug() << "Large point cloud detected, downsampling for automatic extraction";
            std::vector<Point3D> downsampledPoints = samplePointCloudForProcessing(processedPoints, 50000);
            
            // 生成俯视图网格
            auto grid = generateTopViewGrid(downsampledPoints);
            
            // 边缘检测
            auto edgePoints = detectEdges(grid);
            qDebug() << "Detected" << edgePoints.size() << "edge points after downsampling";
            
            // 线段提取
            auto extractedLines = extractLines(edgePoints);
            qDebug() << "Extracted" << extractedLines.size() << "lines after downsampling";
            
            // 拟合墙面
            for (const auto& line : extractedLines) {
                WallSegment wall = fitWallSegment(downsampledPoints, line);
                if (wall.thickness > 0) { // 只添加有效的墙面
                    outline.walls.push_back(wall);
                    qDebug() << "Extracted wall with thickness:" << wall.thickness;
                }
            }
        }
    }
    
    // 4. 优化建筑物轮廓
    if (!outline.walls.empty()) {
        outline = optimizeBuildingOutline(outline);
        qDebug() << "Optimized building outline with" << outline.walls.size() << "walls";
    } else {
        qDebug() << "No walls extracted, creating empty outline";
    }
    
    // 5. 设置高度信息
    if (!processedPoints.empty()) {
        auto minMaxZ = std::minmax_element(processedPoints.begin(), processedPoints.end(),
                                         [](const Point3D& a, const Point3D& b) {
                                             return a.z < b.z;
                                         });
        outline.groundHeight = minMaxZ.first->z;
        outline.roofHeight = minMaxZ.second->z;
    }
    
    m_extractedWallsCount = static_cast<int>(outline.walls.size());
    
    auto endTime = std::chrono::high_resolution_clock::now();
    m_processingTime = std::chrono::duration<double>(endTime - startTime).count();
    
    qDebug() << "Building extraction completed in" << m_processingTime << "seconds";
    qDebug() << "Processed" << m_processedPointsCount << "points";
    qDebug() << "Extracted" << m_extractedWallsCount << "wall segments";
    
    return outline;
}

std::vector<Point3D> BuildingExtractor::preprocessPointCloud(const std::vector<Point3D>& pointCloud,
                                                             double groundThreshold,
                                                             double noiseThreshold)
{
    // 使用参数阈值
    m_groundThreshold = groundThreshold;
    
    // 1. 移除地面点
    auto filteredPoints = removeGroundPoints(pointCloud);
    
    // 2. 移除噪声点（使用noiseThreshold参数）
    filteredPoints = removeNoisePointsWithThreshold(filteredPoints, noiseThreshold);
    
    // 3. 按高度过滤（保留建筑物高度的点）
    filteredPoints = filterPointsByHeight(filteredPoints, 0.5, 20.0);
    
    return filteredPoints;
}

std::vector<Point3D> BuildingExtractor::removeGroundPoints(const std::vector<Point3D>& points)
{
    std::vector<Point3D> filtered;
    
    if (points.empty()) return filtered;
    
    // 计算地面高度（使用最低点作为地面参考）
    auto minZ = std::min_element(points.begin(), points.end(),
                                [](const Point3D& a, const Point3D& b) { return a.z < b.z; });
    double groundLevel = minZ->z + m_groundThreshold;
    
    // 过滤掉地面附近的点
    for (const auto& point : points) {
        if (point.z > groundLevel) {
            filtered.push_back(point);
        }
    }
    
    return filtered;
}

std::vector<Point3D> BuildingExtractor::removeNoisePoints(const std::vector<Point3D>& points)
{
    std::vector<Point3D> filtered;
    
    // 简单的统计滤波器
    for (size_t i = 0; i < points.size(); ++i) {
        const auto& center = points[i];
        
        // 计算邻近点的平均距离
        double totalDistance = 0.0;
        int neighborCount = 0;
        
        for (size_t j = 0; j < points.size(); ++j) {
            if (i == j) continue;
            
            double dx = center.x - points[j].x;
            double dy = center.y - points[j].y;
            double dz = center.z - points[j].z;
            double distance = std::sqrt(dx*dx + dy*dy + dz*dz);
            
            if (distance < 1.0) { // 1米范围内的邻居
                totalDistance += distance;
                neighborCount++;
            }
        }
        
        // 如果有足够的邻居，保留该点
        if (neighborCount >= 5) {
            double avgDistance = totalDistance / neighborCount;
            if (avgDistance < 0.5) { // 平均距离不太大
                filtered.push_back(center);
            }
        }
    }
    
    return filtered;
}

std::vector<Point3D> BuildingExtractor::removeNoisePointsWithThreshold(const std::vector<Point3D>& points, double threshold)
{
    std::vector<Point3D> filtered;
    
    // 使用阈值的统计滤波器
    for (size_t i = 0; i < points.size(); ++i) {
        const auto& center = points[i];
        
        // 计算邻近点的平均距离
        double totalDistance = 0.0;
        int neighborCount = 0;
        
        for (size_t j = 0; j < points.size(); ++j) {
            if (i == j) continue;
            
            double dx = center.x - points[j].x;
            double dy = center.y - points[j].y;
            double dz = center.z - points[j].z;
            double distance = std::sqrt(dx*dx + dy*dy + dz*dz);
            
            if (distance < 1.0) { // 1米范围内的邻居
                totalDistance += distance;
                neighborCount++;
            }
        }
        
        // 如果有足够的邻居，保留该点
        if (neighborCount >= 5) {
            double avgDistance = totalDistance / neighborCount;
            if (avgDistance < threshold) { // 使用传入的阈值
                filtered.push_back(center);
            }
        }
    }
    
    return filtered;
}

std::vector<Point3D> BuildingExtractor::samplePointCloudForProcessing(const std::vector<Point3D>& pointCloud, int maxPoints)
{
    if (static_cast<int>(pointCloud.size()) <= maxPoints) {
        return pointCloud; // 不需要采样
    }
    
    std::vector<Point3D> sampledPoints;
    sampledPoints.reserve(maxPoints);
    
    // 使用系统随机数生成器进行采样
    std::random_device rd;
    std::mt19937 gen(rd());
    std::uniform_int_distribution<size_t> dis(0, pointCloud.size() - 1);
    
    // 使用集合避免重复采样
    std::set<size_t> selectedIndices;
    
    while (selectedIndices.size() < static_cast<size_t>(maxPoints) && 
           selectedIndices.size() < pointCloud.size()) {
        size_t index = dis(gen);
        selectedIndices.insert(index);
    }
    
    // 提取选中的点
    for (size_t index : selectedIndices) {
        sampledPoints.push_back(pointCloud[index]);
    }
    
    return sampledPoints;
}

std::vector<Point3D> BuildingExtractor::filterPointsByHeight(const std::vector<Point3D>& points,
                                                            double minHeight, double maxHeight)
{
    std::vector<Point3D> filtered;
    
    for (const auto& point : points) {
        if (point.z >= minHeight && point.z <= maxHeight) {
            filtered.push_back(point);
        }
    }
    
    return filtered;
}

std::vector<std::vector<double>> BuildingExtractor::generateTopViewGrid(const std::vector<Point3D>& pointCloud,
                                                                       double resolution, double gridSize)
{
    // 计算边界
    if (pointCloud.empty()) return {};
    
    auto minMaxX = std::minmax_element(pointCloud.begin(), pointCloud.end(),
                                      [](const Point3D& a, const Point3D& b) { return a.x < b.x; });
    auto minMaxY = std::minmax_element(pointCloud.begin(), pointCloud.end(),
                                      [](const Point3D& a, const Point3D& b) { return a.y < b.y; });
    
    double minX = minMaxX.first->x;
    double maxX = minMaxX.second->x;
    double minY = minMaxY.first->y;
    double maxY = minMaxY.second->y;
    
    // 使用gridSize参数限制网格大小
    if (maxX - minX > gridSize) maxX = minX + gridSize;
    if (maxY - minY > gridSize) maxY = minY + gridSize;
    
    // 创建网格
    int cols = static_cast<int>((maxX - minX) / resolution) + 1;
    int rows = static_cast<int>((maxY - minY) / resolution) + 1;
    
    std::vector<std::vector<double>> grid(rows, std::vector<double>(cols, 0.0));
    
    // 填充网格（使用最大高度）
    for (const auto& point : pointCloud) {
        int col = static_cast<int>((point.x - minX) / resolution);
        int row = static_cast<int>((point.y - minY) / resolution);
        
        if (row >= 0 && row < rows && col >= 0 && col < cols) {
            grid[row][col] = std::max(grid[row][col], static_cast<double>(point.z));
        }
    }
    
    return grid;
}

std::vector<QVector2D> BuildingExtractor::detectEdges(const std::vector<std::vector<double>>& grid,
                                                      double threshold)
{
    std::vector<QVector2D> edgePoints;
    
    if (grid.empty() || grid[0].empty()) return edgePoints;
    
    int rows = static_cast<int>(grid.size());
    int cols = static_cast<int>(grid[0].size());
    
    // 使用Sobel算子进行边缘检测
    for (int i = 1; i < rows - 1; ++i) {
        for (int j = 1; j < cols - 1; ++j) {
            if (grid[i][j] == 0.0) continue; // 跳过空单元格
            
            // Sobel X方向
            double gx = -grid[i-1][j-1] + grid[i-1][j+1]
                       -2*grid[i][j-1] + 2*grid[i][j+1]
                       -grid[i+1][j-1] + grid[i+1][j+1];
            
            // Sobel Y方向
            double gy = -grid[i-1][j-1] -2*grid[i-1][j] -grid[i-1][j+1]
                       +grid[i+1][j-1] +2*grid[i+1][j] +grid[i+1][j+1];
            
            double magnitude = std::sqrt(gx*gx + gy*gy);
            
            if (magnitude > threshold) {
                edgePoints.push_back(QVector2D(j * m_gridResolution, i * m_gridResolution));
            }
        }
    }
    
    return edgePoints;
}

std::vector<QLineF> BuildingExtractor::extractLines(const std::vector<QVector2D>& edgePoints,
                                                   double minLineLength, double maxLineGap)
{
    std::vector<QLineF> lines;
    
    if (edgePoints.size() < 2) return lines;
    
    // 简化的线段提取：使用RANSAC算法
    std::random_device rd;
    std::mt19937 gen(rd());
    
    for (int iteration = 0; iteration < 1000; ++iteration) {
        // 随机选择两个点
        std::uniform_int_distribution<> dis(0, static_cast<int>(edgePoints.size()) - 1);
        int idx1 = dis(gen);
        int idx2 = dis(gen);
        
        if (idx1 == idx2) continue;
        
        QLineF line(edgePoints[idx1].toPointF(), edgePoints[idx2].toPointF());
        
        // 计算内点
        std::vector<QVector2D> inliers;
        for (const auto& point : edgePoints) {
            double distance = calculateDistanceToLine(point, line);
            if (distance < maxLineGap) { // 使用maxLineGap参数作为阈值
                inliers.push_back(point);
            }
        }
        
        // 如果有足够的内点，拟合线段
        if (inliers.size() >= 10) {
            // 计算线段的端点
            QVector2D minPoint = inliers[0];
            QVector2D maxPoint = inliers[0];
            
            for (const auto& point : inliers) {
                if (point.x() < minPoint.x()) minPoint = point;
                if (point.x() > maxPoint.x()) maxPoint = point;
            }
            
            QLineF fittedLine(minPoint.toPointF(), maxPoint.toPointF());
            
            // 检查线段长度
            if (fittedLine.length() >= minLineLength) {
                lines.push_back(fittedLine);
            }
        }
    }
    
    return lines;
}

WallSegment BuildingExtractor::fitWallSegment(const std::vector<Point3D>& points,
                                            const QLineF& guideline,
                                            double searchRadius)
{
    WallSegment wall;
    
    // 1. 在指导线附近搜索点
    auto nearbyPoints = findPointsNearLine(points, guideline, searchRadius);
    
    if (nearbyPoints.empty()) {
        return wall;
    }
    
    // 2. 规则化墙面线段
    wall.line = regularizeWallLine(guideline);
    
    // 3. 计算墙面厚度
    std::vector<double> distances;
    for (const auto& point : nearbyPoints) {
        QVector2D point2D(point.x, point.y);
        distances.push_back(calculateDistanceToLine(point2D, wall.line));
    }
    
    if (!distances.empty()) {
        std::sort(distances.begin(), distances.end());
        wall.thickness = distances[distances.size() * 0.8] * 2; // 使用80%分位数
    }
    
    // 4. 计算墙面高度
    auto minMaxZ = std::minmax_element(nearbyPoints.begin(), nearbyPoints.end(),
                                     [](const Point3D& a, const Point3D& b) { return a.z < b.z; });
    wall.height = minMaxZ.second->z - minMaxZ.first->z;
    
    // 5. 生成墙面轮廓
    QVector2D dir = QVector2D(wall.line.dx(), wall.line.dy()).normalized();
    QVector2D normal(-dir.y(), dir.x());
    
    QVector2D p1 = QVector2D(wall.line.p1()) + normal * (wall.thickness / 2);
    QVector2D p2 = QVector2D(wall.line.p2()) + normal * (wall.thickness / 2);
    QVector2D p3 = QVector2D(wall.line.p2()) - normal * (wall.thickness / 2);
    QVector2D p4 = QVector2D(wall.line.p1()) - normal * (wall.thickness / 2);
    
    wall.footprint << p1.toPointF() << p2.toPointF() << p3.toPointF() << p4.toPointF();
    
    // 6. 保存相关点
    wall.points.reserve(nearbyPoints.size());
    for (const auto& point : nearbyPoints) {
        wall.points.push_back(QVector3D(point.x, point.y, point.z));
    }
    
    return wall;
}

QLineF BuildingExtractor::regularizeWallLine(const QLineF& line, double angleStep)
{
    // 计算线段角度
    double angle = std::atan2(line.dy(), line.dx()) * 180.0 / M_PI;
    
    // 规则化角度
    double regularizedAngle = std::round(angle / angleStep) * angleStep;
    double regularizedAngleRad = regularizedAngle * M_PI / 180.0;
    
    // 计算线段中点
    QPointF center = line.center();
    
    // 计算新的端点
    double halfLength = line.length() / 2.0;
    double dx = halfLength * std::cos(regularizedAngleRad);
    double dy = halfLength * std::sin(regularizedAngleRad);
    
    QPointF p1 = center - QPointF(dx, dy);
    QPointF p2 = center + QPointF(dx, dy);
    
    return QLineF(p1, p2);
}

BuildingOutline BuildingExtractor::optimizeBuildingOutline(const BuildingOutline& outline)
{
    BuildingOutline optimized = outline;
    
    // 1. 合并平行墙面
    std::vector<WallSegment> mergedWalls;
    std::vector<bool> processed(outline.walls.size(), false);
    
    for (size_t i = 0; i < outline.walls.size(); ++i) {
        if (processed[i]) continue;
        
        WallSegment current = outline.walls[i];
        processed[i] = true;
        
        // 查找平行的墙面
        for (size_t j = i + 1; j < outline.walls.size(); ++j) {
            if (processed[j]) continue;
            
            QLineF mergedLine = mergeParallelLines(current.line, outline.walls[j].line);
            if (mergedLine != current.line) {
                current.line = mergedLine;
                current.thickness = std::max(current.thickness, outline.walls[j].thickness);
                processed[j] = true;
            }
        }
        
        mergedWalls.push_back(current);
    }
    
    optimized.walls = mergedWalls;
    
    // 2. 生成外边界
    std::vector<QLineF> wallLines;
    for (const auto& wall : optimized.walls) {
        wallLines.push_back(wall.line);
    }
    
    optimized.outerBoundary = traceBoundary(wallLines);
    
    // 3. 提取角点
    for (int i = 0; i < optimized.outerBoundary.size(); ++i) {
        QPointF point = optimized.outerBoundary.at(i);
        optimized.cornerPoints.push_back(QVector3D(point.x(), point.y(), optimized.groundHeight));
    }
    
    return optimized;
}

QVector2D BuildingExtractor::projectTo2D(const QVector3D& point)
{
    return QVector2D(point.x(), point.y());
}

QVector3D BuildingExtractor::unprojectFrom2D(const QVector2D& point, double height)
{
    return QVector3D(point.x(), point.y(), height);
}

double BuildingExtractor::calculateDistanceToLine(const QVector2D& point, const QLineF& line)
{
    QLineF normal = line.normalVector();
    normal.translate(point.toPointF() - line.p1());
    
    QPointF intersection;
    if (line.intersects(normal, &intersection) == QLineF::BoundedIntersection) {
        return QVector2D(intersection - point.toPointF()).length();
    }
    
    return std::min(QVector2D(line.p1() - point.toPointF()).length(),
                   QVector2D(line.p2() - point.toPointF()).length());
}

double BuildingExtractor::calculateDistanceBetweenLines(const QLineF& line1, const QLineF& line2)
{
    // 计算两条平行线之间的距离
    // 取line1的中点到line2的距离
    QPointF center1 = line1.center();
    QVector2D center1Vec(center1);
    
    return calculateDistanceToLine(center1Vec, line2);
}

std::vector<Point3D> BuildingExtractor::findPointsNearLine(const std::vector<Point3D>& points,
                                                         const QLineF& line,
                                                         double maxDistance)
{
    std::vector<Point3D> nearbyPoints;
    
    for (const auto& point : points) {
        QVector2D point2D(point.x, point.y);
        double distance = calculateDistanceToLine(point2D, line);
        
        if (distance <= maxDistance) {
            nearbyPoints.push_back(point);
        }
    }
    
    return nearbyPoints;
}

QLineF BuildingExtractor::extendLine(const QLineF& line, double distance)
{
    QVector2D dir = QVector2D(line.dx(), line.dy()).normalized();
    
    QPointF p1 = line.p1() - dir.toPointF() * distance;
    QPointF p2 = line.p2() + dir.toPointF() * distance;
    
    return QLineF(p1, p2);
}

QLineF BuildingExtractor::mergeParallelLines(const QLineF& line1, const QLineF& line2,
                                             double maxAngleDiff, double maxDistance)
{
    // 计算角度差
    double angle1 = std::atan2(line1.dy(), line1.dx());
    double angle2 = std::atan2(line2.dy(), line2.dx());
    double angleDiff = std::abs(angle1 - angle2) * 180.0 / M_PI;
    
    if (angleDiff > 90.0) angleDiff = 180.0 - angleDiff;
    
    if (angleDiff > maxAngleDiff) {
        return line1; // 不平行，不合并
    }
    
    // 检查线段之间的距离
    double distance = calculateDistanceBetweenLines(line1, line2);
    if (distance > maxDistance) {
        return line1; // 距离太远，不合并
    }
    
    // 计算平均角度
    double avgAngle = (angle1 + angle2) / 2.0;
    double avgAngleRad = avgAngle * M_PI / 180.0;
    
    // 计算合并后的端点
    std::vector<QPointF> endpoints = {line1.p1(), line1.p2(), line2.p1(), line2.p2()};
    
    QPointF minPoint = endpoints[0];
    QPointF maxPoint = endpoints[0];
    
    for (const auto& point : endpoints) {
        if (point.x() < minPoint.x()) minPoint = point;
        if (point.x() > maxPoint.x()) maxPoint = point;
    }
    
    // 创建新的线段
    QPointF center = (minPoint + maxPoint) / 2.0;
    double halfLength = QLineF(minPoint, maxPoint).length() / 2.0;
    
    double dx = halfLength * std::cos(avgAngleRad);
    double dy = halfLength * std::sin(avgAngleRad);
    
    QPointF p1 = center - QPointF(dx, dy);
    QPointF p2 = center + QPointF(dx, dy);
    
    return QLineF(p1, p2);
}

QPolygonF BuildingExtractor::traceBoundary(const std::vector<QLineF>& lines)
{
    if (lines.empty()) return QPolygonF();
    
    QPolygonF boundary;
    std::vector<QLineF> remainingLines = lines;
    
    // 从第一条线开始
    QLineF currentLine = remainingLines[0];
    boundary << currentLine.p1() << currentLine.p2();
    remainingLines.erase(remainingLines.begin());
    
    // 追踪边界
    while (!remainingLines.empty()) {
        bool found = false;
        QPointF currentEnd = boundary.last();
        
        for (size_t i = 0; i < remainingLines.size(); ++i) {
            const QLineF& line = remainingLines[i];
            
            // 检查是否与当前端点相连
            if (QVector2D(line.p1() - currentEnd).length() < 0.5) {
                boundary << line.p2();
                remainingLines.erase(remainingLines.begin() + i);
                found = true;
                break;
            } else if (QVector2D(line.p2() - currentEnd).length() < 0.5) {
                boundary << line.p1();
                remainingLines.erase(remainingLines.begin() + i);
                found = true;
                break;
            }
        }
        
        if (!found) {
            break;
        }
    }
    
    return boundary;
}

std::vector<QPolygonF> BuildingExtractor::findInnerHoles(const QPolygonF& outerBoundary,
                                                 const std::vector<Point3D>& points)
{
    std::vector<QPolygonF> holes;
    
    // 简化的内边界检测：基于点云密度分析
    // 这是一个基础实现，可以根据需要改进
    
    if (outerBoundary.size() < 3) return holes;
    
    // 计算外边界包围盒
    QRectF bounds = outerBoundary.boundingRect();
    
    // 创建网格分析点云密度
    double gridResolution = 0.5;
    int cols = static_cast<int>(bounds.width() / gridResolution) + 1;
    int rows = static_cast<int>(bounds.height() / gridResolution) + 1;
    
    std::vector<std::vector<int>> densityGrid(rows, std::vector<int>(cols, 0));
    
    // 统计每个网格的点数
    for (const auto& point : points) {
        QPointF pt(point.x, point.y);
        if (bounds.contains(pt)) {
            int col = static_cast<int>((pt.x() - bounds.left()) / gridResolution);
            int row = static_cast<int>((pt.y() - bounds.top()) / gridResolution);
            
            if (row >= 0 && row < rows && col >= 0 && col < cols) {
                densityGrid[row][col]++;
            }
        }
    }
    
    // 寻找低密度区域（潜在的空洞）
    for (int i = 1; i < rows - 1; ++i) {
        for (int j = 1; j < cols - 1; ++j) {
            if (densityGrid[i][j] < 3) { // 低密度阈值
                // 检查周围是否都是高密度
                bool surroundedByHighDensity = true;
                for (int di = -1; di <= 1; ++di) {
                    for (int dj = -1; dj <= 1; ++dj) {
                        if (densityGrid[i + di][j + dj] >= 5) {
                            surroundedByHighDensity = false;
                            break;
                        }
                    }
                    if (!surroundedByHighDensity) break;
                }
                
                if (surroundedByHighDensity) {
                    // 创建一个简单的矩形空洞
                    QPointF holeCenter(bounds.left() + j * gridResolution,
                                     bounds.top() + i * gridResolution);
                    QRectF holeRect(holeCenter - QPointF(gridResolution, gridResolution),
                                  holeCenter + QPointF(gridResolution, gridResolution));
                    
                    QPolygonF hole;
                    hole << holeRect.topLeft() << holeRect.topRight()
                         << holeRect.bottomRight() << holeRect.bottomLeft();
                    
                    holes.push_back(hole);
                }
            }
        }
    }
    
    return holes;
}

bool BuildingExtractor::fitPlaneRANSAC(const std::vector<Point3D>& points,
                                     QVector3D& normal,
                                     double& distance,
                                     int maxIterations,
                                     double threshold)
{
    if (points.size() < 3) return false;
    
    std::random_device rd;
    std::mt19937 gen(rd());
    std::uniform_int_distribution<> dis(0, static_cast<int>(points.size()) - 1);
    
    int bestInliers = 0;
    QVector3D bestNormal;
    double bestDistance = 0.0;
    
    for (int iter = 0; iter < maxIterations; ++iter) {
        // 随机选择3个点
        int idx1 = dis(gen);
        int idx2 = dis(gen);
        int idx3 = dis(gen);
        
        if (idx1 == idx2 || idx2 == idx3 || idx1 == idx3) continue;
        
        const Point3D& p1 = points[idx1];
        const Point3D& p2 = points[idx2];
        const Point3D& p3 = points[idx3];
        
        // 计算平面法向量
        QVector3D v1(p2.x - p1.x, p2.y - p1.y, p2.z - p1.z);
        QVector3D v2(p3.x - p1.x, p3.y - p1.y, p3.z - p1.z);
        
        QVector3D currentNormal = QVector3D::crossProduct(v1, v2).normalized();
        double currentDistance = -(currentNormal.x() * p1.x + 
                                 currentNormal.y() * p1.y + 
                                 currentNormal.z() * p1.z);
        
        // 计算内点
        int inliers = 0;
        for (const auto& point : points) {
            double dist = std::abs(currentNormal.x() * point.x + 
                                  currentNormal.y() * point.y + 
                                  currentNormal.z() * point.z + currentDistance);
            
            if (dist < threshold) {
                inliers++;
            }
        }
        
        // 更新最佳平面
        if (inliers > bestInliers) {
            bestInliers = inliers;
            bestNormal = currentNormal;
            bestDistance = currentDistance;
        }
    }
    
    if (bestInliers >= 3) {
        normal = bestNormal;
        distance = bestDistance;
        return true;
    }
    
    return false;
}