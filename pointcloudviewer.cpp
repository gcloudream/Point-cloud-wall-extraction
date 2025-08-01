#include "pointcloudviewer.h"
#include <QDebug>
#include <algorithm>
#include <cmath>

PointCloudViewer::PointCloudViewer(QWidget *parent)
    : QOpenGLWidget(parent)
    , m_rotationX(0)
    , m_rotationY(0)
    , m_scale(1.0f)
    , m_mousePressed(false)
    , m_pointSize(3.0f)
{
    setFixedSize(800, 600);
    setWindowTitle("简化OpenGL点云显示器");
    setFocusPolicy(Qt::StrongFocus);
}

PointCloudViewer::~PointCloudViewer()
{
}

void PointCloudViewer::initializeGL()
{
    initializeOpenGLFunctions();
    
    // 设置背景色
    glClearColor(0.2f, 0.2f, 0.2f, 1.0f);
    
    // 启用深度测试
    glEnable(GL_DEPTH_TEST);
    
    // 设置点的大小
    glPointSize(m_pointSize);
    
    // 初始化视图矩阵
    m_viewMatrix.setToIdentity();
    m_viewMatrix.translate(0, 0, -10);
}

void PointCloudViewer::paintGL()
{
    // 清除颜色和深度缓冲
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    
    if (m_points.empty()) {
        return;
    }
    
    // 设置矩阵模式为模型视图
    glMatrixMode(GL_MODELVIEW);
    
    // 计算模型视图矩阵
    QMatrix4x4 modelViewMatrix = m_viewMatrix;
    modelViewMatrix.translate(-m_center);
    modelViewMatrix.rotate(m_rotationX, 1.0f, 0.0f, 0.0f);
    modelViewMatrix.rotate(m_rotationY, 0.0f, 1.0f, 0.0f);
    modelViewMatrix.scale(m_scale);
    
    glLoadMatrixf(modelViewMatrix.constData());
    
    // 设置投影矩阵
    glMatrixMode(GL_PROJECTION);
    glLoadMatrixf(m_projectionMatrix.constData());
    
    // 回到模型视图矩阵
    glMatrixMode(GL_MODELVIEW);
    
    // 设置点大小
    glPointSize(m_pointSize);
    
    // 使用数组渲染以提高性能
    if (m_points.size() > 10000) {
        renderPointsWithArrays();
    } else {
        renderPointsImmediate();
    }
}

void PointCloudViewer::resizeGL(int width, int height)
{
    glViewport(0, 0, width, height);
    
    m_projectionMatrix.setToIdentity();
    m_projectionMatrix.perspective(45.0f, float(width) / float(height), 0.1f, 1000.0f);
}

void PointCloudViewer::setPointCloud(const std::vector<Point3D>& points)
{
    m_points = points;
    calculateBounds();
    
    // 调整点大小基于点云规模
    if (points.size() > 200000) {
        m_pointSize = 1.0f; // 小点
    } else if (points.size() > 50000) {
        m_pointSize = 2.0f; // 中等点
    } else {
        m_pointSize = 3.0f; // 默认点
    }
    
    // 强制重绘
    update();
}

void PointCloudViewer::calculateBounds()
{
    if (m_points.empty()) {
        m_center = QVector3D(0, 0, 0);
        m_scale = 1.0f;
        return;
    }
    
    QVector3D minBound(m_points[0].x, m_points[0].y, m_points[0].z);
    QVector3D maxBound = minBound;
    
    for (const auto& point : m_points) {
        minBound.setX(std::min(minBound.x(), point.x));
        minBound.setY(std::min(minBound.y(), point.y));
        minBound.setZ(std::min(minBound.z(), point.z));
        
        maxBound.setX(std::max(maxBound.x(), point.x));
        maxBound.setY(std::max(maxBound.y(), point.y));
        maxBound.setZ(std::max(maxBound.z(), point.z));
    }
    
    m_center = (minBound + maxBound) * 0.5f;
    
    // 自动调整初始缩放
    QVector3D size = maxBound - minBound;
    float maxSize = std::max({size.x(), size.y(), size.z()});
    if (maxSize > 0) {
        m_scale = 5.0f / maxSize;  // 调整缩放因子
    } else {
        m_scale = 1.0f;
    }
    
}

void PointCloudViewer::mousePressEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton) {
        m_lastMousePos = event->pos();
        m_mousePressed = true;
    }
}

void PointCloudViewer::mouseMoveEvent(QMouseEvent *event)
{
    if (m_mousePressed && event->buttons() & Qt::LeftButton) {
        QPoint delta = event->pos() - m_lastMousePos;
        m_rotationX += delta.y() * 0.5f;
        m_rotationY += delta.x() * 0.5f;
        
        // 限制X轴旋转
        m_rotationX = std::max(-90.0f, std::min(90.0f, m_rotationX));
        
        update();
    }
    m_lastMousePos = event->pos();
}

void PointCloudViewer::wheelEvent(QWheelEvent *event)
{
    float delta = event->angleDelta().y() / 120.0f;
    float scaleFactor = 1.0f + delta * 0.1f;
    
    m_scale *= scaleFactor;
    m_scale = std::max(0.01f, std::min(100.0f, m_scale));
    
    update();
}

void PointCloudViewer::renderPointsImmediate()
{
    // 传统的立即模式渲染，适用于小量点云
    glBegin(GL_POINTS);
    for (const auto& point : m_points) {
        glColor3f(point.r, point.g, point.b);
        glVertex3f(point.x, point.y, point.z);
    }
    glEnd();
}

void PointCloudViewer::renderPointsWithArrays()
{
    // 使用数组渲染，适用于大量点云
    if (m_points.empty()) return;
    
    size_t pointCount = m_points.size();
    
    // 准备顶点数组
    std::vector<float> vertices;
    std::vector<float> colors;
    vertices.reserve(pointCount * 3);
    colors.reserve(pointCount * 3);
    
    for (const auto& point : m_points) {
        vertices.push_back(point.x);
        vertices.push_back(point.y);
        vertices.push_back(point.z);
        
        colors.push_back(point.r);
        colors.push_back(point.g);
        colors.push_back(point.b);
    }
    
    // 启用客户端状态
    glEnableClientState(GL_VERTEX_ARRAY);
    glEnableClientState(GL_COLOR_ARRAY);
    
    // 设置数组指针
    glVertexPointer(3, GL_FLOAT, 0, vertices.data());
    glColorPointer(3, GL_FLOAT, 0, colors.data());
    
    // 绘制所有点
    glDrawArrays(GL_POINTS, 0, static_cast<GLsizei>(pointCount));
    
    // 禁用客户端状态
    glDisableClientState(GL_VERTEX_ARRAY);
    glDisableClientState(GL_COLOR_ARRAY);
    
    // 检查OpenGL错误（保留错误日志）
    GLenum error = glGetError();
    if (error != GL_NO_ERROR) {
        qDebug() << "OpenGL array rendering error:" << error;
    }
}