#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QMainWindow>
#include <QFileDialog>
#include <QMessageBox>
#include <QFileInfo>
#include <QDir>
#include <QProgressDialog>
#include <QApplication>
#include <QTimer>
#include "point3d.h"
#include "pcdconverter.h"
#include "wireframewindow.h"

QT_BEGIN_NAMESPACE
namespace Ui {
class MainWindow;
}
QT_END_NAMESPACE

class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    MainWindow(QWidget *parent = nullptr);
    ~MainWindow();

private slots:
    void openPlyFile();
    void showTestPointCloud();
    void convertPcdFile();
    void openWireframeWindow();
    void onPointCloudLoaded(const std::vector<Point3D>& points, const QString& fileName);

private:
    // 点云采样函数
    std::vector<Point3D> samplePointCloud(const std::vector<Point3D>& points, int maxPoints = 500000);
    
    // 异步加载函数
    void loadPointCloudAsync(const QString& fileName);
    
    // 真正的异步加载函数（在新线程中运行）
    void loadPointCloudInThread(const QString& fileName);
    
      
    Ui::MainWindow *ui;
    std::vector<Point3D> currentPointCloud; // 存储当前加载的点云数据
    WireframeWindow* wireframeWindow;       // 线框图窗口
    
    // 大文件处理的最大点数限制
    static const int MAX_POINTS_FOR_DISPLAY = 100000;
    static const int MAX_POINTS_FOR_EXTRACTION = 50000;
};
#endif // MAINWINDOW_H
