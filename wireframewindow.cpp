#include "wireframewindow.h"
#include <QApplication>
#include <QStatusBar>
#include <QToolBar>
#include <QAction>
#include <QIcon>
#include <QMenu>
#include <QMenuBar>
#include <QGraphicsScene>
#include <QGraphicsEllipseItem>
#include <QGraphicsLineItem>
#include <QGraphicsPolygonItem>
#include <QBrush>
#include <QPen>
#include <QColor>
#include <QPointF>
#include <QPolygonF>
#include <QTransform>
#include <QFileDialog>
#include <QMessageBox>
#include <QTextStream>
#include <QDateTime>
#include <QProgressDialog>
#include <cmath>
#include <algorithm>
#include <QDebug>

// TopDownView 实现
TopDownView::TopDownView(QWidget *parent)
    : QGraphicsView(parent)
    , m_scene(new QGraphicsScene(this))
    , m_interactionMode(SelectMode)
    , m_panning(false)
    , m_nextPointId(1)
    , m_nextLineId(1)
    , m_drawingLine(false)
    , m_lineStartPoint(nullptr)
    , m_tempLineItem(nullptr)
    , m_scale(1.0)
    , m_offset(0, 0)
    , m_pointCloudColor(100, 100, 100, 150)
    , m_annotationPointColor(255, 0, 0)
    , m_annotationLineColor(0, 0, 255)
    , m_wallColor(0, 255, 0, 100)
    , m_boundaryColor(0, 255, 0)
    , m_selectedColor(255, 255, 0)
{
    setScene(m_scene);
    setRenderHint(QPainter::Antialiasing);
    setDragMode(QGraphicsView::RubberBandDrag);
    setBackgroundBrush(QBrush(QColor(240, 240, 240)));
    
    // 性能优化设置
    setOptimizationFlag(QGraphicsView::DontSavePainterState, true);
    setOptimizationFlag(QGraphicsView::DontAdjustForAntialiasing, true);
    setViewportUpdateMode(QGraphicsView::MinimalViewportUpdate);
    setCacheMode(QGraphicsView::CacheBackground);
    
    // 设置初始视图
    setSceneRect(-100, -100, 200, 200);
    resetView();
    
    // 调试输出
    qDebug() << "TopDownView initialized with mode:" << m_interactionMode;
}

TopDownView::~TopDownView()
{
    clearAnnotations();
}

void TopDownView::setPointCloud(const std::vector<Point3D>& points)
{
    m_pointCloud = points;
    updatePointCloudDisplay();
    zoomToFit();
}

void TopDownView::setAnnotations(const std::vector<AnnotationPoint>& annotationPoints,
                                const std::vector<AnnotationLine>& annotationLines)
{
    m_annotationPoints = annotationPoints;
    m_annotationLines = annotationLines;
    updateAnnotationDisplay();
}

void TopDownView::setBuildingOutline(const BuildingOutline& outline)
{
    m_buildingOutline = outline;
    updateBuildingOutlineDisplay();
}

void TopDownView::resetView()
{
    m_scale = 1.0;
    m_offset = QPointF(0, 0);
    updateTransform();
}

void TopDownView::zoomToFit()
{
    if (m_scene->items().isEmpty()) {
        return;
    }
    
    QRectF itemsRect = m_scene->itemsBoundingRect();
    if (itemsRect.isEmpty()) {
        return;
    }
    
    // 添加边距
    itemsRect.adjust(-10, -10, 10, 10);
    
    // 计算适合的缩放比例
    QRectF viewRect = this->rect();
    double scaleX = viewRect.width() / itemsRect.width();
    double scaleY = viewRect.height() / itemsRect.height();
    m_scale = std::min(scaleX, scaleY) * 0.9; // 留10%边距
    
    // 计算偏移
    m_offset = itemsRect.center();
    
    updateTransform();
}

void TopDownView::setAnnotationMode(bool enabled)
{
    if (enabled) {
        setDragMode(QGraphicsView::NoDrag);
    } else {
        setDragMode(QGraphicsView::RubberBandDrag);
    }
}

void TopDownView::setPointMode()
{
    m_interactionMode = PointMode;
    cancelLineDrawing();
    setCursor(Qt::CrossCursor);
    qDebug() << "Switched to PointMode";
}

void TopDownView::setLineMode()
{
    m_interactionMode = LineMode;
    setCursor(Qt::CrossCursor);
    qDebug() << "Switched to LineMode";
}

void TopDownView::setSelectMode()
{
    m_interactionMode = SelectMode;
    cancelLineDrawing();
    setCursor(Qt::ArrowCursor);
    qDebug() << "Switched to SelectMode";
}

void TopDownView::setInteractionMode(InteractionMode mode)
{
    m_interactionMode = mode;
    cancelLineDrawing();
    
    switch (mode) {
        case SelectMode:
            setCursor(Qt::ArrowCursor);
            break;
        case PointMode:
            setCursor(Qt::CrossCursor);
            break;
        case LineMode:
            setCursor(Qt::CrossCursor);
            break;
        case PanMode:
            setCursor(Qt::OpenHandCursor);
            break;
    }
    
    qDebug() << "Interaction mode changed to:" << mode;
}

void TopDownView::clearAnnotations()
{
    m_annotationPoints.clear();
    m_annotationLines.clear();
    m_selectedPointIds.clear();
    m_selectedLineIds.clear();
    updateAnnotationDisplay();
}

void TopDownView::clearSelectedItems()
{
    m_selectedPointIds.clear();
    m_selectedLineIds.clear();
    updateSelectionDisplay();
}

void TopDownView::deleteSelectedItems()
{
    // 删除选中的点
    for (auto pointId : m_selectedPointIds) {
        m_annotationPoints.erase(
            std::remove_if(m_annotationPoints.begin(), m_annotationPoints.end(),
                          [pointId](const AnnotationPoint& p) { return p.id == pointId; }),
            m_annotationPoints.end());
        
        // 删除相关的线
        m_annotationLines.erase(
            std::remove_if(m_annotationLines.begin(), m_annotationLines.end(),
                          [pointId](const AnnotationLine& l) { 
                              return l.startPointId == pointId || l.endPointId == pointId; 
                          }),
            m_annotationLines.end());
    }
    
    // 删除选中的线
    for (auto lineId : m_selectedLineIds) {
        m_annotationLines.erase(
            std::remove_if(m_annotationLines.begin(), m_annotationLines.end(),
                          [lineId](const AnnotationLine& l) { return l.id == lineId; }),
            m_annotationLines.end());
    }
    
    // 清除选择
    m_selectedPointIds.clear();
    m_selectedLineIds.clear();
    
    updateAnnotationDisplay();
    emit selectionChanged();
}

void TopDownView::mousePressEvent(QMouseEvent *event)
{
    QPointF scenePos = mapToScene(event->pos());
    
    if (event->button() == Qt::LeftButton) {
        qDebug() << "Mouse press at scene position:" << scenePos << "in mode:" << m_interactionMode;
        
        switch (m_interactionMode) {
            case PointMode:
                handlePointClick(scenePos);
                break;
            case LineMode:
                handleLineClick(scenePos);
                break;
            case SelectMode:
                handleSelectClick(scenePos);
                break;
            case PanMode:
                m_panning = true;
                m_lastPanPos = event->pos();
                setCursor(Qt::ClosedHandCursor);
                break;
        }
    } else if (event->button() == Qt::RightButton) {
        // 右键拖拽平移
        m_panning = true;
        m_lastPanPos = event->pos();
        setCursor(Qt::ClosedHandCursor);
    } else if (event->button() == Qt::MiddleButton) {
        // 中键平移
        m_panning = true;
        m_lastPanPos = event->pos();
        setCursor(Qt::ClosedHandCursor);
    }
    
    QGraphicsView::mousePressEvent(event);
}

void TopDownView::mouseMoveEvent(QMouseEvent *event)
{
    QPointF scenePos = mapToScene(event->pos());
    QPointF worldPos = sceneToWorld(scenePos);
    
    if (m_panning) {
        QPointF delta = event->pos() - m_lastPanPos;
        m_offset += delta / m_scale;
        m_lastPanPos = event->pos();
        updateTransform();
    } else if (m_drawingLine && m_tempLineItem) {
        // 更新临时线段
        QLineF line(m_tempLineItem->line().p1(), scenePos);
        m_tempLineItem->setLine(line);
    } else {
        // 查找最近的3D点用于坐标显示
        QVector3D nearest3DPoint;
        double minDistance = std::numeric_limits<double>::max();
        
        for (const auto& point : m_pointCloud) {
            QPointF point2D(point.x, point.y);
            double distance = QLineF(worldPos, point2D).length();
            
            if (distance < minDistance) {
                minDistance = distance;
                nearest3DPoint = QVector3D(point.x, point.y, point.z);
            }
        }
        
        // 发射坐标信号
        if (minDistance < 5.0) { // 5米范围内
            emit mousePositionChanged(worldPos, nearest3DPoint);
        } else {
            emit mousePositionChanged(worldPos, QVector3D(worldPos.x(), worldPos.y(), 0));
        }
    }
    
    QGraphicsView::mouseMoveEvent(event);
}

void TopDownView::mouseReleaseEvent(QMouseEvent *event)
{
    m_panning = false;
    setCursor(Qt::ArrowCursor);
    
    QGraphicsView::mouseReleaseEvent(event);
}

void TopDownView::wheelEvent(QWheelEvent *event)
{
    // 缩放
    double scaleFactor = 1.1;
    if (event->angleDelta().y() > 0) {
        m_scale *= scaleFactor;
    } else {
        m_scale /= scaleFactor;
    }
    
    // 限制缩放范围
    m_scale = std::max(0.01, std::min(m_scale, 100.0));
    
    // 使用优化更新
    setOptimizationFlag(QGraphicsView::DontAdjustForAntialiasing, true);
    updateTransform();
    setOptimizationFlag(QGraphicsView::DontAdjustForAntialiasing, false);
    
    emit viewChanged();
}

void TopDownView::resizeEvent(QResizeEvent *event)
{
    QGraphicsView::resizeEvent(event);
    updateTransform();
}

void TopDownView::updatePointCloudDisplay()
{
    // 清除现有点云项
    for (auto item : m_pointItems) {
        m_scene->removeItem(item);
        delete item;
    }
    m_pointItems.clear();
    
    if (m_pointCloud.empty()) return;
    
    // 计算颜色映射
    auto minMaxZ = std::minmax_element(m_pointCloud.begin(), m_pointCloud.end(),
                                      [](const Point3D& a, const Point3D& b) { return a.z < b.z; });
    double minZ = minMaxZ.first->z;
    double maxZ = minMaxZ.second->z;
    double rangeZ = maxZ - minZ;
    
    // 创建点云图形项
    double pointSize = 2.0;
    for (const auto& point : m_pointCloud) {
        QPointF scenePos = worldToScene(QPointF(point.x, point.y));
        
        // 根据高度计算颜色
        double normalizedZ = (rangeZ > 0) ? (point.z - minZ) / rangeZ : 0;
        int colorValue = static_cast<int>(255 * normalizedZ);
        QColor color(colorValue, 0, 255 - colorValue, 150);
        
        QGraphicsEllipseItem* item = createPointItem(scenePos, pointSize, color);
        m_pointItems.push_back(item);
    }
}

void TopDownView::updateAnnotationDisplay()
{
    // 清除现有标注项
    for (auto item : m_annotationPointItems) {
        m_scene->removeItem(item);
        delete item;
    }
    m_annotationPointItems.clear();
    
    for (auto item : m_annotationLineItems) {
        m_scene->removeItem(item);
        delete item;
    }
    m_annotationLineItems.clear();
    
    // 创建标注点
    for (const auto& point : m_annotationPoints) {
        QPointF scenePos = worldToScene(point.position.toPointF());
        QGraphicsEllipseItem* item = createPointItem(scenePos, 6.0, m_annotationPointColor); // 增大点的大小
        
        // 设置Z值确保点在最上层
        item->setZValue(10);
        
        // 存储点ID用于后续识别
        item->setData(0, point.id);
        
        m_annotationPointItems.push_back(item);
    }
    
    // 创建标注线
    for (const auto& line : m_annotationLines) {
        // 找到线的端点
        QPointF startPos, endPos;
        for (const auto& point : m_annotationPoints) {
            if (point.id == line.startPointId) {
                startPos = worldToScene(point.position.toPointF());
            }
            if (point.id == line.endPointId) {
                endPos = worldToScene(point.position.toPointF());
            }
        }
        
        if (!startPos.isNull() && !endPos.isNull()) {
            QGraphicsLineItem* item = createLineItem(startPos, endPos, m_annotationLineColor);
            item->setZValue(5);
            item->setData(0, line.id);
            m_annotationLineItems.push_back(item);
        }
    }
    
    updateSelectionDisplay();
    
    // 确保场景更新
    m_scene->update();
}

void TopDownView::updateBuildingOutlineDisplay()
{
    // 清除现有轮廓项
    for (auto item : m_wallItems) {
        m_scene->removeItem(item);
        delete item;
    }
    m_wallItems.clear();
    
    if (m_boundaryItem) {
        m_scene->removeItem(m_boundaryItem);
        delete m_boundaryItem;
        m_boundaryItem = nullptr;
    }
    
    // 创建墙面
    for (const auto& wall : m_buildingOutline.walls) {
        QPolygonF scenePolygon;
        for (const auto& point : wall.footprint) {
            scenePolygon.append(worldToScene(point));
        }
        
        QGraphicsPolygonItem* item = createPolygonItem(scenePolygon, m_wallColor);
        item->setZValue(1);
        m_wallItems.push_back(item);
    }
    
    // 创建外边界
    if (!m_buildingOutline.outerBoundary.isEmpty()) {
        QPolygonF sceneBoundary;
        for (const auto& point : m_buildingOutline.outerBoundary) {
            sceneBoundary.append(worldToScene(point));
        }
        
        m_boundaryItem = createPolygonItem(sceneBoundary, m_boundaryColor);
        m_boundaryItem->setZValue(2);
    }
}

QPointF TopDownView::worldToScene(const QPointF& worldPos) const
{
    return (worldPos - m_offset) * m_scale + QPointF(width() / 2, height() / 2);
}

QPointF TopDownView::sceneToWorld(const QPointF& scenePos) const
{
    return (scenePos - QPointF(width() / 2, height() / 2)) / m_scale + m_offset;
}

QGraphicsEllipseItem* TopDownView::createPointItem(const QPointF& pos, double size, const QColor& color)
{
    QGraphicsEllipseItem* item = new QGraphicsEllipseItem(
        pos.x() - size/2, pos.y() - size/2, size, size);
    item->setBrush(QBrush(color));
    item->setPen(QPen(Qt::black, 0.5));
    m_scene->addItem(item);
    return item;
}

QGraphicsLineItem* TopDownView::createLineItem(const QPointF& p1, const QPointF& p2, const QColor& color)
{
    QGraphicsLineItem* item = new QGraphicsLineItem(p1.x(), p1.y(), p2.x(), p2.y());
    item->setPen(QPen(color, 2.0));
    m_scene->addItem(item);
    return item;
}

QGraphicsPolygonItem* TopDownView::createPolygonItem(const QPolygonF& polygon, const QColor& color)
{
    QGraphicsPolygonItem* item = new QGraphicsPolygonItem(polygon);
    item->setBrush(QBrush(color));
    item->setPen(QPen(color.darker(), 1.0));
    m_scene->addItem(item);
    return item;
}

AnnotationPoint* TopDownView::findNearestAnnotationPoint(const QPointF& scenePos, double maxDistance)
{
    AnnotationPoint* nearest = nullptr;
    double minDistance = maxDistance;
    
    for (auto& point : m_annotationPoints) {
        QPointF pointScenePos = worldToScene(point.position.toPointF());
        double distance = QLineF(scenePos, pointScenePos).length();
        
        if (distance < minDistance) {
            minDistance = distance;
            nearest = &point;
        }
    }
    
    return nearest;
}

AnnotationLine* TopDownView::findNearestAnnotationLine(const QPointF& scenePos, double maxDistance)
{
    AnnotationLine* nearest = nullptr;
    double minDistance = maxDistance;
    
    for (auto& line : m_annotationLines) {
        // 找到线的端点
        QPointF startPos, endPos;
        for (const auto& point : m_annotationPoints) {
            if (point.id == line.startPointId) {
                startPos = worldToScene(point.position.toPointF());
            }
            if (point.id == line.endPointId) {
                endPos = worldToScene(point.position.toPointF());
            }
        }
        
        if (!startPos.isNull() && !endPos.isNull()) {
            QLineF lineSegment(startPos, endPos);
            // 计算点到线段的距离
            double distance = calculatePointToLineDistance(scenePos, lineSegment);
            
            if (distance < minDistance) {
                minDistance = distance;
                nearest = &line;
            }
        }
    }
    
    return nearest;
}

void TopDownView::selectPoint(AnnotationPoint* point, bool selected)
{
    if (selected) {
        m_selectedPointIds.insert(point->id);
    } else {
        m_selectedPointIds.erase(point->id);
    }
}

void TopDownView::selectLine(AnnotationLine* line, bool selected)
{
    if (selected) {
        m_selectedLineIds.insert(line->id);
    } else {
        m_selectedLineIds.erase(line->id);
    }
}

void TopDownView::updateSelectionDisplay()
{
    // 更新点的选择状态
    for (auto item : m_annotationPointItems) {
        int pointId = item->data(0).toInt();
        bool isSelected = m_selectedPointIds.find(pointId) != m_selectedPointIds.end();
        
        if (isSelected) {
            item->setPen(QPen(m_selectedColor, 2.0));
            item->setZValue(15);
        } else {
            item->setPen(QPen(Qt::black, 0.5));
            item->setZValue(10);
        }
    }
    
    // 更新线的选择状态
    for (auto item : m_annotationLineItems) {
        int lineId = item->data(0).toInt();
        bool isSelected = m_selectedLineIds.find(lineId) != m_selectedLineIds.end();
        
        if (isSelected) {
            item->setPen(QPen(m_selectedColor, 3.0));
            item->setZValue(8);
        } else {
            item->setPen(QPen(m_annotationLineColor, 2.0));
            item->setZValue(5);
        }
    }
}

void TopDownView::startLineDrawing(AnnotationPoint* startPoint)
{
    m_drawingLine = true;
    m_lineStartPoint = startPoint;
    
    QPointF startPos = worldToScene(startPoint->position.toPointF());
    m_tempLineItem = new QGraphicsLineItem(startPos.x(), startPos.y(), startPos.x(), startPos.y());
    m_tempLineItem->setPen(QPen(m_annotationLineColor, 2.0, Qt::DashLine));
    m_tempLineItem->setZValue(20);
    m_scene->addItem(m_tempLineItem);
}

void TopDownView::finishLineDrawing(AnnotationPoint* endPoint)
{
    if (m_drawingLine && m_lineStartPoint && endPoint && m_lineStartPoint != endPoint) {
        // 创建新的标注线
        AnnotationLine newLine(m_lineStartPoint->id, endPoint->id, getNextLineId());
        m_annotationLines.push_back(newLine);
        
        emit lineAdded(newLine);
        updateAnnotationDisplay();
    }
    
    cancelLineDrawing();
}

void TopDownView::cancelLineDrawing()
{
    m_drawingLine = false;
    m_lineStartPoint = nullptr;
    
    if (m_tempLineItem) {
        m_scene->removeItem(m_tempLineItem);
        delete m_tempLineItem;
        m_tempLineItem = nullptr;
    }
}

void TopDownView::handlePointClick(const QPointF& scenePos)
{
    QPointF worldPos = sceneToWorld(scenePos);
    
    // 查找最近的3D点
    QVector3D nearest3DPoint;
    double minDistance = std::numeric_limits<double>::max();
    
    for (const auto& point : m_pointCloud) {
        QPointF point2D(point.x, point.y);
        double distance = QLineF(worldPos, point2D).length();
        
        if (distance < minDistance) {
            minDistance = distance;
            nearest3DPoint = QVector3D(point.x, point.y, point.z);
        }
    }
    
    if (minDistance < 5.0) { // 增加到5米范围，提高标注成功率
        // 创建新的标注点
        AnnotationPoint newPoint(QVector2D(worldPos), nearest3DPoint, getNextPointId());
        m_annotationPoints.push_back(newPoint);
        
        // 立即更新显示
        updateAnnotationDisplay();
        
        emit pointAdded(newPoint);
        
        // 调试输出
        qDebug() << "Added annotation point at:" << worldPos << "with 3D position:" << nearest3DPoint;
    } else {
        qDebug() << "No nearby point found for annotation. Closest distance:" << minDistance;
    }
}

void TopDownView::handleLineClick(const QPointF& scenePos)
{
    if (m_drawingLine) {
        // 查找最近的标注点作为线的终点
        AnnotationPoint* endPoint = findNearestAnnotationPoint(scenePos, 25.0); // 增加搜索范围
        if (endPoint) {
            finishLineDrawing(endPoint);
            qDebug() << "Finished line drawing from point" << m_lineStartPoint->id << "to point" << endPoint->id;
        } else {
            qDebug() << "No end point found for line drawing";
            cancelLineDrawing();
        }
    } else {
        // 查找最近的标注点作为线的起点
        AnnotationPoint* startPoint = findNearestAnnotationPoint(scenePos, 25.0); // 增加搜索范围
        if (startPoint) {
            startLineDrawing(startPoint);
            qDebug() << "Started line drawing from point" << startPoint->id;
        } else {
            qDebug() << "No start point found for line drawing";
        }
    }
}

void TopDownView::handleSelectClick(const QPointF& scenePos)
{
    // 查找最近的标注点
    AnnotationPoint* nearestPoint = findNearestAnnotationPoint(scenePos, 10.0);
    
    // 查找最近的标注线
    AnnotationLine* nearestLine = findNearestAnnotationLine(scenePos, 5.0);
    
    // 计算距离
    double pointDistance = nearestPoint ? QLineF(scenePos, worldToScene(nearestPoint->position.toPointF())).length() : std::numeric_limits<double>::max();
    double lineDistance = nearestLine ? 5.0 : std::numeric_limits<double>::max(); // 简化处理
    
    // 清除选择（如果没有按住Ctrl）
    if (!(QApplication::keyboardModifiers() & Qt::ControlModifier)) {
        m_selectedPointIds.clear();
        m_selectedLineIds.clear();
    }
    
    // 选择最近的元素
    if (pointDistance < lineDistance && pointDistance < 10.0) {
        selectPoint(nearestPoint, true);
    } else if (lineDistance < 10.0) {
        selectLine(nearestLine, true);
    }
    
    updateSelectionDisplay();
    emit selectionChanged();
}

void TopDownView::updateTransform()
{
    // 使用缓存的变换避免重复计算
    static QTransform cachedTransform;
    static double lastScale = -1;
    static QPointF lastOffset = QPointF(-999, -999);
    
    if (lastScale == m_scale && lastOffset == m_offset) {
        return; // 没有变化，不需要更新
    }
    
    QTransform transform;
    transform.translate(width() / 2, height() / 2);
    transform.scale(m_scale, m_scale);
    transform.translate(-m_offset.x(), -m_offset.y());
    
    setTransform(transform);
    
    // 更新缓存
    lastScale = m_scale;
    lastOffset = m_offset;
    cachedTransform = transform;
}

double TopDownView::calculatePointToLineDistance(const QPointF& point, const QLineF& line)
{
    // 计算点到线段的距离
    // 使用向量投影方法
    
    QPointF lineStart = line.p1();
    QPointF lineEnd = line.p2();
    QPointF lineVec = lineEnd - lineStart;
    QPointF pointVec = point - lineStart;
    
    double lineLengthSquared = lineVec.x() * lineVec.x() + lineVec.y() * lineVec.y();
    
    if (lineLengthSquared == 0) {
        // 线段长度为0，直接计算点到点的距离
        return std::sqrt(pointVec.x() * pointVec.x() + pointVec.y() * pointVec.y());
    }
    
    // 计算投影参数
    double t = (pointVec.x() * lineVec.x() + pointVec.y() * lineVec.y()) / lineLengthSquared;
    
    if (t < 0.0) {
        // 最近点在线段起点之外
        return std::sqrt(pointVec.x() * pointVec.x() + pointVec.y() * pointVec.y());
    } else if (t > 1.0) {
        // 最近点在线段终点之外
        QPointF endVec = point - lineEnd;
        return std::sqrt(endVec.x() * endVec.x() + endVec.y() * endVec.y());
    } else {
        // 最近点在线段上
        QPointF projection = lineStart + t * lineVec;
        QPointF distanceVec = point - projection;
        return std::sqrt(distanceVec.x() * distanceVec.x() + distanceVec.y() * distanceVec.y());
    }
}

// ParameterPanel 实现
ParameterPanel::ParameterPanel(QWidget *parent)
    : QWidget(parent)
{
    setupUI();
}

ParameterPanel::~ParameterPanel()
{
}

void ParameterPanel::setupUI()
{
    QVBoxLayout* mainLayout = new QVBoxLayout(this);
    
    // 创建参数组
    QGroupBox* paramGroup = new QGroupBox("提取参数", this);
    QGridLayout* paramLayout = new QGridLayout(paramGroup);
    
    // 地面阈值
    paramLayout->addWidget(new QLabel("地面阈值:"), 0, 0);
    m_groundThresholdSpin = new QDoubleSpinBox();
    m_groundThresholdSpin->setRange(0.1, 2.0);
    m_groundThresholdSpin->setSingleStep(0.1);
    m_groundThresholdSpin->setValue(0.3);
    m_groundThresholdSpin->setSuffix(" m");
    paramLayout->addWidget(m_groundThresholdSpin, 0, 1);
    
    // 墙面厚度
    paramLayout->addWidget(new QLabel("墙面厚度:"), 1, 0);
    m_wallThicknessSpin = new QDoubleSpinBox();
    m_wallThicknessSpin->setRange(0.1, 1.0);
    m_wallThicknessSpin->setSingleStep(0.05);
    m_wallThicknessSpin->setValue(0.2);
    m_wallThicknessSpin->setSuffix(" m");
    paramLayout->addWidget(m_wallThicknessSpin, 1, 1);
    
    // 墙面高度
    paramLayout->addWidget(new QLabel("墙面高度:"), 2, 0);
    m_wallHeightSpin = new QDoubleSpinBox();
    m_wallHeightSpin->setRange(1.0, 10.0);
    m_wallHeightSpin->setSingleStep(0.5);
    m_wallHeightSpin->setValue(3.0);
    m_wallHeightSpin->setSuffix(" m");
    paramLayout->addWidget(m_wallHeightSpin, 2, 1);
    
    // 搜索半径
    paramLayout->addWidget(new QLabel("搜索半径:"), 3, 0);
    m_searchRadiusSpin = new QDoubleSpinBox();
    m_searchRadiusSpin->setRange(0.5, 5.0);
    m_searchRadiusSpin->setSingleStep(0.5);
    m_searchRadiusSpin->setValue(2.0);
    m_searchRadiusSpin->setSuffix(" m");
    paramLayout->addWidget(m_searchRadiusSpin, 3, 1);
    
    // 网格分辨率
    paramLayout->addWidget(new QLabel("网格分辨率:"), 4, 0);
    m_gridResolutionSpin = new QDoubleSpinBox();
    m_gridResolutionSpin->setRange(0.05, 0.5);
    m_gridResolutionSpin->setSingleStep(0.05);
    m_gridResolutionSpin->setValue(0.1);
    m_gridResolutionSpin->setSuffix(" m");
    paramLayout->addWidget(m_gridResolutionSpin, 4, 1);
    
    mainLayout->addWidget(paramGroup);
    
    // 创建按钮组
    QGroupBox* buttonGroup = new QGroupBox("操作", this);
    QVBoxLayout* buttonLayout = new QVBoxLayout(buttonGroup);
    
    m_extractButton = new QPushButton("提取建筑物", this);
    m_exportButton = new QPushButton("导出线框图", this);
    
    buttonLayout->addWidget(m_extractButton);
    buttonLayout->addWidget(m_exportButton);
    
    mainLayout->addWidget(buttonGroup);
    
    // 添加弹簧
    mainLayout->addStretch();
    
    // 连接信号
    connect(m_groundThresholdSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, &ParameterPanel::parametersChanged);
    connect(m_wallThicknessSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, &ParameterPanel::parametersChanged);
    connect(m_wallHeightSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, &ParameterPanel::parametersChanged);
    connect(m_searchRadiusSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, &ParameterPanel::parametersChanged);
    connect(m_gridResolutionSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, &ParameterPanel::parametersChanged);
    
    connect(m_extractButton, &QPushButton::clicked, this, &ParameterPanel::extractRequested);
    connect(m_exportButton, &QPushButton::clicked, this, &ParameterPanel::exportRequested);
}

double ParameterPanel::getGroundThreshold() const
{
    return m_groundThresholdSpin->value();
}

double ParameterPanel::getWallThickness() const
{
    return m_wallThicknessSpin->value();
}

double ParameterPanel::getWallHeight() const
{
    return m_wallHeightSpin->value();
}

double ParameterPanel::getSearchRadius() const
{
    return m_searchRadiusSpin->value();
}

double ParameterPanel::getGridResolution() const
{
    return m_gridResolutionSpin->value();
}

void ParameterPanel::setGroundThreshold(double value)
{
    m_groundThresholdSpin->setValue(value);
}

void ParameterPanel::setWallThickness(double value)
{
    m_wallThicknessSpin->setValue(value);
}

void ParameterPanel::setWallHeight(double value)
{
    m_wallHeightSpin->setValue(value);
}

void ParameterPanel::setSearchRadius(double value)
{
    m_searchRadiusSpin->setValue(value);
}

void ParameterPanel::setGridResolution(double value)
{
    m_gridResolutionSpin->setValue(value);
}

// WireframeWindow 实现
WireframeWindow::WireframeWindow(QWidget *parent)
    : QMainWindow(parent)
    , m_topDownView(new TopDownView(this))
    , m_parameterPanel(new ParameterPanel(this))
    , m_buildingExtractor(new BuildingExtractor())
{
    setupUI();
    setupToolbar();
    setupConnections();
    
    resize(1200, 800);
    setWindowTitle("建筑物线框图提取工具");
}

WireframeWindow::~WireframeWindow()
{
    delete m_buildingExtractor;
}

void WireframeWindow::setPointCloud(const std::vector<Point3D>& points)
{
    m_pointCloud = points;
    m_topDownView->setPointCloud(points);
    updateStatusBar();
}

void WireframeWindow::closeEvent(QCloseEvent *event)
{
    QMainWindow::closeEvent(event);
}

void WireframeWindow::performExtraction()
{
    extractBuilding();
}

void WireframeWindow::extractBuilding()
{
    if (m_pointCloud.empty()) {
        QMessageBox::warning(this, "警告", "请先加载点云数据");
        return;
    }
    
    // 检查点云大小，对于大型点云给出提示
    if (m_pointCloud.size() > 100000) {
        QMessageBox::StandardButton reply = QMessageBox::question(this, 
            "大型点云文件", 
            QString("当前点云包含 %1 个点，处理可能需要较长时间。\n\n"
                   "建议：\n"
                   "• 添加标注点和线段来指导提取\n"
                   "• 调整参数以加快处理速度\n\n"
                   "是否继续？").arg(m_pointCloud.size()),
            QMessageBox::Yes | QMessageBox::No,
            QMessageBox::Yes);
        
        if (reply == QMessageBox::No) {
            return;
        }
    }
    
    // 获取参数
    m_buildingExtractor->setGroundThreshold(m_parameterPanel->getGroundThreshold());
    m_buildingExtractor->setWallThickness(m_parameterPanel->getWallThickness());
    m_buildingExtractor->setWallHeight(m_parameterPanel->getWallHeight());
    m_buildingExtractor->setSearchRadius(m_parameterPanel->getSearchRadius());
    
    // 获取标注数据
    auto annotationPoints = m_topDownView->getAnnotationPoints();
    auto annotationLines = m_topDownView->getAnnotationLines();
    
    // 创建进度对话框
    QProgressDialog progressDialog(this);
    progressDialog.setWindowTitle("建筑物提取");
    progressDialog.setLabelText("正在提取建筑物轮廓，请稍候...");
    progressDialog.setRange(0, 0); // 不确定进度
    progressDialog.setModal(true);
    progressDialog.setCancelButton(nullptr);
    progressDialog.show();
    
    // 处理事件以显示进度对话框
    QApplication::processEvents();
    
    // 执行提取
    QApplication::setOverrideCursor(Qt::WaitCursor);
    
    m_buildingOutline = m_buildingExtractor->extractBuilding(m_pointCloud, annotationPoints, annotationLines);
    
    QApplication::restoreOverrideCursor();
    progressDialog.close();
    
    // 更新显示
    m_topDownView->setBuildingOutline(m_buildingOutline);
    updateStatusBar();
    
    QMessageBox::information(this, "完成", 
                           QString("建筑物提取完成！\n"
                                  "处理点数: %1\n"
                                  "提取墙面: %2\n"
                                  "处理时间: %3 秒")
                           .arg(m_buildingExtractor->getProcessedPointsCount())
                           .arg(m_buildingExtractor->getExtractedWallsCount())
                           .arg(m_buildingExtractor->getProcessingTime(), 0, 'f', 2));
}

void WireframeWindow::exportWireframe()
{
    if (m_buildingOutline.walls.empty()) {
        QMessageBox::warning(this, "警告", "请先提取建筑物线框图");
        return;
    }
    
    QString fileName = QFileDialog::getSaveFileName(this, "导出线框图", 
                                                  QString(), 
                                                  "DXF Files (*.dxf);;SVG Files (*.svg);;JSON Files (*.json)");
    
    if (fileName.isEmpty()) {
        return;
    }
    
    bool success = false;
    
    if (fileName.endsWith(".dxf", Qt::CaseInsensitive)) {
        success = exportToDXF(fileName);
    } else if (fileName.endsWith(".svg", Qt::CaseInsensitive)) {
        success = exportToSVG(fileName);
    } else if (fileName.endsWith(".json", Qt::CaseInsensitive)) {
        success = exportToJSON(fileName);
    } else {
        QMessageBox::warning(this, "错误", "不支持的文件格式");
        return;
    }
    
    if (success) {
        QMessageBox::information(this, "成功", "线框图导出成功！");
    } else {
        QMessageBox::warning(this, "错误", "线框图导出失败！");
    }
}

void WireframeWindow::updateParameterPanel()
{
    // 可以在这里根据当前数据调整参数范围
}

void WireframeWindow::handleAnnotationChange()
{
    updateStatusBar();
}

void WireframeWindow::updateStatusBar()
{
    if (m_pointCountLabel) {
        m_pointCountLabel->setText(QString("点云: %1").arg(m_pointCloud.size()));
    }
    
    if (m_wallCountLabel) {
        m_wallCountLabel->setText(QString("墙面: %1").arg(m_buildingOutline.walls.size()));
    }
    
    auto points = m_topDownView->getAnnotationPoints();
    auto lines = m_topDownView->getAnnotationLines();
    
    if (m_statusLabel) {
        m_statusLabel->setText(QString("标注点: %1, 标注线: %2").arg(points.size()).arg(lines.size()));
    }
}

void WireframeWindow::setupUI()
{
    // 创建中央窗口部件
    QWidget* centralWidget = new QWidget(this);
    setCentralWidget(centralWidget);
    
    // 创建水平布局
    QHBoxLayout* mainLayout = new QHBoxLayout(centralWidget);
    
    // 创建分割器
    m_splitter = new QSplitter(Qt::Horizontal, this);
    
    // 左侧：俯视图
    m_splitter->addWidget(m_topDownView);
    
    // 右侧：参数面板
    m_splitter->addWidget(m_parameterPanel);
    
    // 设置分割器比例
    m_splitter->setStretchFactor(0, 3);
    m_splitter->setStretchFactor(1, 1);
    
    mainLayout->addWidget(m_splitter);
    
    // 创建状态栏
    statusBar()->addWidget(m_statusLabel = new QLabel());
    statusBar()->addWidget(m_pointCountLabel = new QLabel());
    statusBar()->addWidget(m_wallCountLabel = new QLabel());
    statusBar()->addWidget(m_coordinateLabel = new QLabel());
    
    updateStatusBar();
}

void WireframeWindow::setupToolbar()
{
    m_toolBar = addToolBar("工具栏");
    
    // 选择工具
    m_selectAction = new QAction("选择", this);
    m_selectAction->setCheckable(true);
    m_selectAction->setChecked(true);
    m_toolBar->addAction(m_selectAction);
    
    // 点标注工具
    m_pointAction = new QAction("标注点", this);
    m_pointAction->setCheckable(true);
    m_toolBar->addAction(m_pointAction);
    
    // 线标注工具
    m_lineAction = new QAction("标注线", this);
    m_lineAction->setCheckable(true);
    m_toolBar->addAction(m_lineAction);
    
    // 平移工具
    m_panAction = new QAction("平移", this);
    m_panAction->setCheckable(true);
    m_toolBar->addAction(m_panAction);
    
    m_toolBar->addSeparator();
    
    // 清除标注
    m_clearAction = new QAction("清除标注", this);
    m_toolBar->addAction(m_clearAction);
    
    // 删除选中
    m_deleteAction = new QAction("删除选中", this);
    m_toolBar->addAction(m_deleteAction);
    
    // 连接信号
    connect(m_selectAction, &QAction::triggered, this, [this]() {
        m_topDownView->setSelectMode();
        updateToolbarState();
    });
    
    connect(m_pointAction, &QAction::triggered, this, [this]() {
        m_topDownView->setPointMode();
        updateToolbarState();
    });
    
    connect(m_lineAction, &QAction::triggered, this, [this]() {
        m_topDownView->setLineMode();
        updateToolbarState();
    });
    
    connect(m_panAction, &QAction::triggered, this, [this]() {
        m_topDownView->setInteractionMode(TopDownView::PanMode);
        updateToolbarState();
    });
    
    connect(m_clearAction, &QAction::triggered, this, [this]() {
        m_topDownView->clearAnnotations();
        handleAnnotationChange();
    });
    
    connect(m_deleteAction, &QAction::triggered, this, [this]() {
        m_topDownView->deleteSelectedItems();
        handleAnnotationChange();
    });
}

void WireframeWindow::setupConnections()
{
    // 参数变化
    connect(m_parameterPanel, &ParameterPanel::parametersChanged, this, &WireframeWindow::updateParameterPanel);
    
    // 提取和导出
    connect(m_parameterPanel, &ParameterPanel::extractRequested, this, &WireframeWindow::extractBuilding);
    connect(m_parameterPanel, &ParameterPanel::exportRequested, this, &WireframeWindow::exportWireframe);
    
    // 标注变化
    connect(m_topDownView, &TopDownView::pointAdded, this, &WireframeWindow::handleAnnotationChange);
    connect(m_topDownView, &TopDownView::lineAdded, this, &WireframeWindow::handleAnnotationChange);
    connect(m_topDownView, &TopDownView::selectionChanged, this, &WireframeWindow::handleAnnotationChange);
    connect(m_topDownView, &TopDownView::viewChanged, this, &WireframeWindow::updateStatusBar);
    
    // 鼠标位置变化
    connect(m_topDownView, &TopDownView::mousePositionChanged, this, [this](const QPointF& /*worldPos*/, const QVector3D& nearestPoint) {
        if (m_coordinateLabel) {
            m_coordinateLabel->setText(QString("坐标: X=%.2f Y=%.2f Z=%.2f").arg(nearestPoint.x()).arg(nearestPoint.y()).arg(nearestPoint.z()));
        }
    });
}

void WireframeWindow::updateDisplay()
{
    m_topDownView->update();
    updateStatusBar();
}

void WireframeWindow::updateToolbarState()
{
    // 更新工具栏按钮状态
    m_selectAction->setChecked(m_topDownView->getInteractionMode() == TopDownView::SelectMode);
    m_pointAction->setChecked(m_topDownView->getInteractionMode() == TopDownView::PointMode);
    m_lineAction->setChecked(m_topDownView->getInteractionMode() == TopDownView::LineMode);
    m_panAction->setChecked(m_topDownView->getInteractionMode() == TopDownView::PanMode);
}

bool WireframeWindow::exportToDXF(const QString& filename)
{
    // 简化的DXF导出
    QFile file(filename);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        return false;
    }
    
    QTextStream out(&file);
    
    // DXF头部
    out << "0\nSECTION\n";
    out << "2\nENTITIES\n";
    
    // 导出墙面
    for (const auto& wall : m_buildingOutline.walls) {
        for (int i = 0; i < wall.footprint.size(); ++i) {
            QPointF p1 = wall.footprint.at(i);
            QPointF p2 = wall.footprint.at((i + 1) % wall.footprint.size());
            
            // 线段实体
            out << "0\nLINE\n";
            out << "8\nWALLS\n"; // 图层
            out << "10\n" << p1.x() << "\n";
            out << "20\n" << p1.y() << "\n";
            out << "11\n" << p2.x() << "\n";
            out << "21\n" << p2.y() << "\n";
        }
    }
    
    // 导出外边界
    if (!m_buildingOutline.outerBoundary.isEmpty()) {
        for (int i = 0; i < m_buildingOutline.outerBoundary.size(); ++i) {
            QPointF p1 = m_buildingOutline.outerBoundary.at(i);
            QPointF p2 = m_buildingOutline.outerBoundary.at((i + 1) % m_buildingOutline.outerBoundary.size());
            
            // 线段实体
            out << "0\nLINE\n";
            out << "8\nBOUNDARY\n"; // 图层
            out << "10\n" << p1.x() << "\n";
            out << "20\n" << p1.y() << "\n";
            out << "11\n" << p2.x() << "\n";
            out << "21\n" << p2.y() << "\n";
        }
    }
    
    // DXF尾部
    out << "0\nENDSEC\n";
    out << "0\nEOF\n";
    
    file.close();
    return true;
}

bool WireframeWindow::exportToSVG(const QString& filename)
{
    // 简化的SVG导出
    QFile file(filename);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        return false;
    }
    
    QTextStream out(&file);
    
    // 计算边界
    QRectF bounds;
    for (const auto& wall : m_buildingOutline.walls) {
        bounds = bounds.united(wall.footprint.boundingRect());
    }
    if (!m_buildingOutline.outerBoundary.isEmpty()) {
        bounds = bounds.united(m_buildingOutline.outerBoundary.boundingRect());
    }
    
    // 添加边距
    bounds.adjust(-10, -10, 10, 10);
    
    // SVG头部
    out << "<svg width=\"" << bounds.width() << "\" height=\"" << bounds.height() << "\" ";
    out << "viewBox=\"" << bounds.left() << " " << bounds.top() << " " << bounds.width() << " " << bounds.height() << "\" ";
    out << "xmlns=\"http://www.w3.org/2000/svg\">\n";
    
    // 导出墙面
    for (const auto& wall : m_buildingOutline.walls) {
        out << "<polygon points=\"";
        for (const auto& point : wall.footprint) {
            out << point.x() << "," << point.y() << " ";
        }
        out << "\" fill=\"lightgreen\" stroke=\"darkgreen\" stroke-width=\"1\"/>\n";
    }
    
    // 导出外边界
    if (!m_buildingOutline.outerBoundary.isEmpty()) {
        out << "<polygon points=\"";
        for (const auto& point : m_buildingOutline.outerBoundary) {
            out << point.x() << "," << point.y() << " ";
        }
        out << "\" fill=\"none\" stroke=\"red\" stroke-width=\"2\"/>\n";
    }
    
    // SVG尾部
    out << "</svg>\n";
    
    file.close();
    return true;
}

bool WireframeWindow::exportToJSON(const QString& filename)
{
    // 简化的JSON导出
    QFile file(filename);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        return false;
    }
    
    QTextStream out(&file);
    
    out << "{\n";
    out << "  \"building\": {\n";
    out << "    \"groundHeight\": " << m_buildingOutline.groundHeight << ",\n";
    out << "    \"roofHeight\": " << m_buildingOutline.roofHeight << ",\n";
    out << "    \"walls\": [\n";
    
    for (size_t i = 0; i < m_buildingOutline.walls.size(); ++i) {
        const auto& wall = m_buildingOutline.walls[i];
        out << "      {\n";
        out << "        \"thickness\": " << wall.thickness << ",\n";
        out << "        \"height\": " << wall.height << ",\n";
        out << "        \"footprint\": [";
        
        for (int j = 0; j < wall.footprint.size(); ++j) {
            QPointF p = wall.footprint.at(j);
            out << "[" << p.x() << "," << p.y() << "]";
            if (j < wall.footprint.size() - 1) out << ",";
        }
        
        out << "]\n";
        out << "      }";
        if (i < m_buildingOutline.walls.size() - 1) out << ",";
        out << "\n";
    }
    
    out << "    ],\n";
    out << "    \"outerBoundary\": [";
    
    for (int i = 0; i < m_buildingOutline.outerBoundary.size(); ++i) {
        QPointF p = m_buildingOutline.outerBoundary.at(i);
        out << "[" << p.x() << "," << p.y() << "]";
        if (i < m_buildingOutline.outerBoundary.size() - 1) out << ",";
    }
    
    out << "]\n";
    out << "  }\n";
    out << "}\n";
    
    file.close();
    return true;
}