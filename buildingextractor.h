#ifndef BUILDINGEXTRACTOR_H
#define BUILDINGEXTRACTOR_H

#include <vector>
#include <QVector2D>
#include <QVector3D>
#include <QPolygonF>
#include <QLineF>
#include "point3d.h"

// 标注点结构
struct AnnotationPoint {
    QVector2D position;  // 2D位置 (俯视图)
    QVector3D original3D; // 原始3D位置
    int id;              // 唯一标识符
    bool selected;       // 是否被选中
    
    AnnotationPoint() : id(-1), selected(false) {}
    AnnotationPoint(const QVector2D& pos, const QVector3D& original, int pointId) 
        : position(pos), original3D(original), id(pointId), selected(false) {}
};

// 标注线段结构
struct AnnotationLine {
    int startPointId;    // 起始点ID
    int endPointId;      // 终止点ID
    int id;              // 唯一标识符
    bool selected;       // 是否被选中
    
    AnnotationLine() : startPointId(-1), endPointId(-1), id(-1), selected(false) {}
    AnnotationLine(int startId, int endId, int lineId) 
        : startPointId(startId), endPointId(endId), id(lineId), selected(false) {}
};

// 墙面结构
struct WallSegment {
    QLineF line;         // 墙面线段
    double thickness;    // 墙面厚度
    double height;       // 墙面高度
    QPolygonF footprint; // 墙面多边形轮廓
    std::vector<QVector3D> points; // 构成墙面的点云数据
    
    WallSegment() : thickness(0.2), height(3.0) {}
};

// 建筑物轮廓结构
struct BuildingOutline {
    std::vector<WallSegment> walls;           // 墙面段
    QPolygonF outerBoundary;                  // 外边界
    std::vector<QPolygonF> innerBoundaries;  // 内边界（空洞）
    std::vector<QVector3D> cornerPoints;      // 角点
    double groundHeight;                     // 地面高度
    double roofHeight;                       // 屋顶高度
};

class BuildingExtractor
{
public:
    BuildingExtractor();
    
    // 核心处理函数
    BuildingOutline extractBuilding(const std::vector<Point3D>& pointCloud,
                                   const std::vector<AnnotationPoint>& points,
                                   const std::vector<AnnotationLine>& lines);
    
    // 点云预处理
    std::vector<Point3D> preprocessPointCloud(const std::vector<Point3D>& pointCloud,
                                             double groundThreshold = 0.3,
                                             double noiseThreshold = 0.1);
    
    // 大型点云采样
    std::vector<Point3D> samplePointCloudForProcessing(const std::vector<Point3D>& pointCloud, 
                                                        int maxPoints = 100000);
    
    // 俯视图网格生成
    std::vector<std::vector<double>> generateTopViewGrid(const std::vector<Point3D>& pointCloud,
                                                         double resolution = 0.1,
                                                         double gridSize = 50.0);
    
    // 边缘检测
    std::vector<QVector2D> detectEdges(const std::vector<std::vector<double>>& grid,
                                      double threshold = 0.5);
    
    // 线段提取
    std::vector<QLineF> extractLines(const std::vector<QVector2D>& edgePoints,
                                    double minLineLength = 1.0,
                                    double maxLineGap = 0.5);
    
    // 墙面拟合
    WallSegment fitWallSegment(const std::vector<Point3D>& points,
                              const QLineF& guideline,
                              double searchRadius = 2.0);
    
    // 规则化墙面
    QLineF regularizeWallLine(const QLineF& line, 
                             double angleStep = 45.0);  // 角度步长（度）
    
    // 建筑物轮廓优化
    BuildingOutline optimizeBuildingOutline(const BuildingOutline& outline);
    
    // 设置参数
    void setGroundThreshold(double threshold) { m_groundThreshold = threshold; }
    void setWallThickness(double thickness) { m_wallThickness = thickness; }
    void setWallHeight(double height) { m_wallHeight = height; }
    void setSearchRadius(double radius) { m_searchRadius = radius; }
    
    // 获取处理统计信息
    int getProcessedPointsCount() const { return m_processedPointsCount; }
    int getExtractedWallsCount() const { return m_extractedWallsCount; }
    double getProcessingTime() const { return m_processingTime; }

private:
    // 参数
    double m_groundThreshold;     // 地面高度阈值
    double m_wallThickness;       // 墙面厚度
    double m_wallHeight;          // 墙面高度
    double m_searchRadius;        // 搜索半径
    double m_gridResolution;      // 网格分辨率
    
    // 统计信息
    int m_processedPointsCount;
    int m_extractedWallsCount;
    double m_processingTime;
    
    // 内部辅助函数
    std::vector<Point3D> removeGroundPoints(const std::vector<Point3D>& points);
    std::vector<Point3D> removeNoisePoints(const std::vector<Point3D>& points);
    std::vector<Point3D> removeNoisePointsWithThreshold(const std::vector<Point3D>& points, double threshold);
    std::vector<Point3D> filterPointsByHeight(const std::vector<Point3D>& points,
                                              double minHeight, double maxHeight);
    
    QVector2D projectTo2D(const QVector3D& point);
    QVector3D unprojectFrom2D(const QVector2D& point, double height);
    
    double calculateDistanceToLine(const QVector2D& point, const QLineF& line);
    double calculateDistanceBetweenLines(const QLineF& line1, const QLineF& line2);
    std::vector<Point3D> findPointsNearLine(const std::vector<Point3D>& points,
                                           const QLineF& line,
                                           double maxDistance);
    
    // RANSAC平面拟合
    bool fitPlaneRANSAC(const std::vector<Point3D>& points,
                       QVector3D& normal,
                       double& distance,
                       int maxIterations = 1000,
                       double threshold = 0.1);
    
    // 几何计算
    QLineF extendLine(const QLineF& line, double distance);
    QLineF mergeParallelLines(const QLineF& line1, const QLineF& line2, 
                             double maxAngleDiff = 15.0, 
                             double maxDistance = 0.5);
    
    // 边界跟踪
    QPolygonF traceBoundary(const std::vector<QLineF>& lines);
    std::vector<QPolygonF> findInnerHoles(const QPolygonF& outerBoundary,
                                         const std::vector<Point3D>& points);
};

#endif // BUILDINGEXTRACTOR_H