#ifndef WIREFRAMEWINDOW_H
#define WIREFRAMEWINDOW_H

#include <QMainWindow>
#include <QWidget>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QGridLayout>
#include <QPushButton>
#include <QSlider>
#include <QSpinBox>
#include <QDoubleSpinBox>
#include <QLabel>
#include <QComboBox>
#include <QGroupBox>
#include <QTabWidget>
#include <QSplitter>
#include <QFileDialog>
#include <QMessageBox>
#include <QGraphicsView>
#include <QGraphicsScene>
#include <QGraphicsEllipseItem>
#include <QGraphicsLineItem>
#include <QGraphicsPolygonItem>
#include <QMouseEvent>
#include <QWheelEvent>
#include <QPointF>
#include <QPolygonF>
#include <QTransform>
#include <QColor>
#include <QBrush>
#include <QPen>
#include <vector>
#include <set>
#include "point3d.h"
#include "buildingextractor.h"

// 俯视图显示组件
class TopDownView : public QGraphicsView
{
    Q_OBJECT

public:
    // 交互模式枚举
    enum InteractionMode {
        SelectMode,
        PointMode,
        LineMode,
        PanMode
    };
    
    explicit TopDownView(QWidget *parent = nullptr);
    ~TopDownView();
    
    // 设置点云数据
    void setPointCloud(const std::vector<Point3D>& points);
    
    // 设置标注数据
    void setAnnotations(const std::vector<AnnotationPoint>& annotationPoints,
                       const std::vector<AnnotationLine>& annotationLines);
    
    // 设置建筑物轮廓
    void setBuildingOutline(const BuildingOutline& outline);
    
    // 视图控制
    void resetView();
    void zoomToFit();
    
    // 标注模式
    void setAnnotationMode(bool enabled);
    void setPointMode();   // 点标注模式
    void setLineMode();    // 线标注模式
    void setSelectMode();  // 选择模式
    void setInteractionMode(InteractionMode mode);
    
    // 获取标注数据
    std::vector<AnnotationPoint> getAnnotationPoints() const { return m_annotationPoints; }
    std::vector<AnnotationLine> getAnnotationLines() const { return m_annotationLines; }
    
    // 获取交互模式
    InteractionMode getInteractionMode() const { return m_interactionMode; }
    
    // 清除标注
    void clearAnnotations();
    void clearSelectedItems();
    
    // 删除选中的项目
    void deleteSelectedItems();

signals:
    void pointAdded(const AnnotationPoint& point);
    void lineAdded(const AnnotationLine& line);
    void selectionChanged();
    void viewChanged();
    void mousePositionChanged(const QPointF& worldPos, const QVector3D& nearestPoint);

protected:
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;

private:
    // 场景和图形项
    QGraphicsScene* m_scene;
    
    // 点云图形项
    std::vector<QGraphicsEllipseItem*> m_pointItems;
    
    // 标注图形项
    std::vector<QGraphicsEllipseItem*> m_annotationPointItems;
    std::vector<QGraphicsLineItem*> m_annotationLineItems;
    
    // 建筑物轮廓图形项
    std::vector<QGraphicsPolygonItem*> m_wallItems;
    QGraphicsPolygonItem* m_boundaryItem;
    
    // 数据
    std::vector<Point3D> m_pointCloud;
    std::vector<AnnotationPoint> m_annotationPoints;
    std::vector<AnnotationLine> m_annotationLines;
    BuildingOutline m_buildingOutline;
    
    // 交互状态
    InteractionMode m_interactionMode;
    bool m_panning;
    QPoint m_lastPanPos;
    int m_nextPointId;
    int m_nextLineId;
    
    // 线绘制状态
    bool m_drawingLine;
    AnnotationPoint* m_lineStartPoint;
    QGraphicsLineItem* m_tempLineItem;
    
    // 选择状态
    std::set<int> m_selectedPointIds;
    std::set<int> m_selectedLineIds;
    
    // 视图参数
    double m_scale;
    QPointF m_offset;
    
    // 颜色配置
    QColor m_pointCloudColor;
    QColor m_annotationPointColor;
    QColor m_annotationLineColor;
    QColor m_wallColor;
    QColor m_boundaryColor;
    QColor m_selectedColor;
    
    // 私有方法
    void updatePointCloudDisplay();
    void updateAnnotationDisplay();
    void updateBuildingOutlineDisplay();
    
    QPointF worldToScene(const QPointF& worldPos) const;
    QPointF sceneToWorld(const QPointF& scenePos) const;
    
    QGraphicsEllipseItem* createPointItem(const QPointF& pos, double size, const QColor& color);
    QGraphicsLineItem* createLineItem(const QPointF& p1, const QPointF& p2, const QColor& color);
    QGraphicsPolygonItem* createPolygonItem(const QPolygonF& polygon, const QColor& color);
    
    AnnotationPoint* findNearestAnnotationPoint(const QPointF& scenePos, double maxDistance = 10.0);
    AnnotationLine* findNearestAnnotationLine(const QPointF& scenePos, double maxDistance = 5.0);
    
    void selectPoint(AnnotationPoint* point, bool selected);
    void selectLine(AnnotationLine* line, bool selected);
    void updateSelectionDisplay();
    
    int getNextPointId() { return m_nextPointId++; }
    int getNextLineId() { return m_nextLineId++; }
    
    void startLineDrawing(AnnotationPoint* startPoint);
    void finishLineDrawing(AnnotationPoint* endPoint);
    void cancelLineDrawing();
    
    // 事件处理函数
    void handlePointClick(const QPointF& scenePos);
    void handleLineClick(const QPointF& scenePos);
    void handleSelectClick(const QPointF& scenePos);
    
    // 视图变换
    void updateTransform();
    
    // 辅助函数
    double calculatePointToLineDistance(const QPointF& point, const QLineF& line);
};

// 参数控制面板
class ParameterPanel : public QWidget
{
    Q_OBJECT

public:
    explicit ParameterPanel(QWidget *parent = nullptr);
    ~ParameterPanel();
    
    // 获取参数值
    double getGroundThreshold() const;
    double getWallThickness() const;
    double getWallHeight() const;
    double getSearchRadius() const;
    double getGridResolution() const;
    
    // 设置参数值
    void setGroundThreshold(double value);
    void setWallThickness(double value);
    void setWallHeight(double value);
    void setSearchRadius(double value);
    void setGridResolution(double value);

signals:
    void parametersChanged();
    void extractRequested();
    void exportRequested();

private:
    QDoubleSpinBox* m_groundThresholdSpin;
    QDoubleSpinBox* m_wallThicknessSpin;
    QDoubleSpinBox* m_wallHeightSpin;
    QDoubleSpinBox* m_searchRadiusSpin;
    QDoubleSpinBox* m_gridResolutionSpin;
    
    QPushButton* m_extractButton;
    QPushButton* m_exportButton;
    
    // 私有方法
    void setupUI();
};

// 主线框窗口
class WireframeWindow : public QMainWindow
{
    Q_OBJECT

public:
    explicit WireframeWindow(QWidget *parent = nullptr);
    ~WireframeWindow();
    
    // 设置点云数据
    void setPointCloud(const std::vector<Point3D>& points);
    
    // 获取提取结果
    BuildingOutline getBuildingOutline() const { return m_buildingOutline; }
    
    // 获取俯视图
    TopDownView* getTopDownView() const { return m_topDownView; }
    
    // 公开的提取方法
    void performExtraction();

protected:
    void closeEvent(QCloseEvent *event) override;

private slots:
    void extractBuilding();
    void exportWireframe();
    void updateParameterPanel();
    void handleAnnotationChange();
    void updateStatusBar();

private:
    // UI组件
    TopDownView* m_topDownView;
    ParameterPanel* m_parameterPanel;
    QTabWidget* m_tabWidget;
    QSplitter* m_splitter;
    
    // 数据
    std::vector<Point3D> m_pointCloud;
    BuildingOutline m_buildingOutline;
    BuildingExtractor* m_buildingExtractor;
    
    // 状态栏
    QLabel* m_statusLabel;
    QLabel* m_pointCountLabel;
    QLabel* m_wallCountLabel;
    QLabel* m_coordinateLabel;
    
    // 工具栏
    QToolBar* m_toolBar;
    QAction* m_selectAction;
    QAction* m_pointAction;
    QAction* m_lineAction;
    QAction* m_panAction;
    QAction* m_clearAction;
    QAction* m_deleteAction;
    
    // 私有方法
    void setupUI();
    void setupToolbar();
    void setupConnections();
    
    void updateDisplay();
    void updateToolbarState();
    
    // 导出功能
    bool exportToDXF(const QString& filename);
    bool exportToSVG(const QString& filename);
    bool exportToJSON(const QString& filename);
};

#endif // WIREFRAMEWINDOW_H