#ifndef POINTCLOUDVIEWER_H
#define POINTCLOUDVIEWER_H

#include <QOpenGLWidget>
#include <QOpenGLFunctions>
#include <QMatrix4x4>
#include <QVector3D>
#include <QMouseEvent>
#include <QWheelEvent>
#include <vector>
#include "point3d.h"

class PointCloudViewer : public QOpenGLWidget, protected QOpenGLFunctions
{
    Q_OBJECT

public:
    explicit PointCloudViewer(QWidget *parent = nullptr);
    ~PointCloudViewer();

    void setPointCloud(const std::vector<Point3D>& points);

protected:
    void initializeGL() override;
    void paintGL() override;
    void resizeGL(int width, int height) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;

private:
    void calculateBounds();
    void renderPointsImmediate();
    void renderPointsWithArrays();

    // 点云数据
    std::vector<Point3D> m_points;

    // 变换矩阵
    QMatrix4x4 m_projectionMatrix;
    QMatrix4x4 m_viewMatrix;
    QMatrix4x4 m_modelMatrix;

    // 交互控制
    QPoint m_lastMousePos;
    float m_rotationX;
    float m_rotationY;
    float m_scale;
    bool m_mousePressed;

    // 边界信息
    QVector3D m_center;
    float m_pointSize;
};

#endif // POINTCLOUDVIEWER_H