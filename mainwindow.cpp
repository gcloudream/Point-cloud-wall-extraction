#include "mainwindow.h"
#include "ui_mainwindow.h"
#include "pointcloudloader.h"
#include "pointcloudviewer.h"
#include <QApplication>

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
    , ui(new Ui::MainWindow)
    , wireframeWindow(nullptr)
{
    ui->setupUi(this);
    
    // Connect the buttons to their slots
    connect(ui->openPlyButton, &QPushButton::clicked, this, &MainWindow::openPlyFile);
    connect(ui->testButton, &QPushButton::clicked, this, &MainWindow::showTestPointCloud);
    connect(ui->convertPcdButton, &QPushButton::clicked, this, &MainWindow::convertPcdFile);
    connect(ui->wireframeButton, &QPushButton::clicked, this, &MainWindow::openWireframeWindow);
}

MainWindow::~MainWindow()
{
    delete ui;
    
    // 清理线框窗口
    if (wireframeWindow) {
        delete wireframeWindow;
        wireframeWindow = nullptr;
    }
}

void MainWindow::openPlyFile()
{
    QString fileName = QFileDialog::getOpenFileName(this,
        tr("打开点云文件"), "",
        tr("Point Cloud files (*.ply *.pcd);;PLY files (*.ply);;PCD files (*.pcd);;All files (*.*)"));
    
    if (fileName.isEmpty()) {
        return; // User cancelled
    }
    
    // Validate file exists and is readable
    QFileInfo fileInfo(fileName);
    if (!fileInfo.exists()) {
        QMessageBox::warning(this, tr("错误"), 
            tr("文件不存在：%1").arg(fileName));
        return;
    }
    
    if (!fileInfo.isReadable()) {
        QMessageBox::warning(this, tr("错误"), 
            tr("无法读取文件：%1").arg(fileName));
        return;
    }
    
    // 使用异步加载处理大文件
    loadPointCloudAsync(fileName);
}

void MainWindow::showTestPointCloud()
{
    std::vector<Point3D> testPoints;
    
    // 创建一个简单的立方体点云用于测试
    for (int x = -10; x <= 10; x += 2) {
        for (int y = -10; y <= 10; y += 2) {
            for (int z = -10; z <= 10; z += 2) {
                Point3D point;
                point.x = x;
                point.y = y;
                point.z = z;
                
                // 根据位置设置颜色
                point.r = (x + 10) / 20.0f;
                point.g = (y + 10) / 20.0f;
                point.b = (z + 10) / 20.0f;
                
                testPoints.push_back(point);
            }
        }
    }
    
    // 保存当前点云数据
    currentPointCloud = testPoints;
    
    if (!testPoints.empty()) {
        PointCloudViewer* viewer = new PointCloudViewer();
        viewer->setAttribute(Qt::WA_DeleteOnClose);
        viewer->setWindowTitle(tr("点云查看器 - 测试数据"));
        viewer->resize(800, 600);
        viewer->setPointCloud(testPoints);
        viewer->show();
        
        statusBar()->showMessage(tr("生成测试点云：%1 个点").arg(testPoints.size()), 3000);
    }
}


void MainWindow::convertPcdFile()
{
    QString inputFile = QFileDialog::getOpenFileName(this,
        tr("选择要转换的PCD文件"), "",
        tr("PCD files (*.pcd);;All files (*.*)"));
    
    if (inputFile.isEmpty()) {
        return; // User cancelled
    }
    
    // Validate input file
    QFileInfo inputInfo(inputFile);
    if (!inputInfo.exists()) {
        QMessageBox::warning(this, tr("错误"), 
            tr("输入文件不存在：%1").arg(inputFile));
        return;
    }
    
    if (!inputInfo.isReadable()) {
        QMessageBox::warning(this, tr("错误"), 
            tr("无法读取输入文件：%1").arg(inputFile));
        return;
    }
    
    QString outputFile = QFileDialog::getSaveFileName(this,
        tr("保存转换后的PCD文件"), 
        inputFile.replace(".pcd", "_converted.pcd"),
        tr("PCD files (*.pcd);;All files (*.*)"));
    
    if (outputFile.isEmpty()) {
        return; // User cancelled
    }
    
    // Validate output directory is writable
    QFileInfo outputInfo(outputFile);
    QDir outputDir = outputInfo.dir();
    if (!outputDir.exists()) {
        QMessageBox::warning(this, tr("错误"), 
            tr("输出目录不存在：%1").arg(outputDir.path()));
        return;
    }
    
    // 显示进度对话框
    QMessageBox progressBox(this);
    progressBox.setWindowTitle("转换中");
    progressBox.setText("正在转换PCD文件，请稍候...");
    progressBox.setStandardButtons(QMessageBox::NoButton);
    progressBox.show();
    
    // 处理事件以显示进度对话框
    QApplication::processEvents();
    
    // 执行转换
    bool success = PCDConverter::convertCompressedToAscii(inputFile, outputFile);
    
    progressBox.close();
    
    if (success) {
        QMessageBox::information(this, "转换成功", 
            QString("PCD文件已成功转换为ASCII格式！\n\n"
                   "输入文件: %1\n"
                   "输出文件: %2\n\n"
                   "转换后的文件可以在项目中正常加载。").arg(inputFile, outputFile));
    } else {
        QMessageBox::warning(this, "转换失败", 
            QString("无法转换PCD文件。\n\n"
                   "可能的原因：\n"
                   "• 文件格式不支持\n"
                   "• 文件损坏\n"
                   "• 权限不足\n\n"
                   "请检查控制台输出以获取详细信息。"));
    }
}

void MainWindow::loadPointCloudAsync(const QString& fileName)
{
    // 创建进度对话框
    QProgressDialog* progressDialog = new QProgressDialog(this);
    progressDialog->setWindowTitle(tr("加载点云文件"));
    progressDialog->setLabelText(tr("正在加载点云文件，请稍候..."));
    progressDialog->setRange(0, 0); // 不确定进度
    progressDialog->setModal(true);
    progressDialog->setCancelButton(nullptr); // 不允许取消
    progressDialog->show();
    
    // 处理事件以显示进度对话框
    QApplication::processEvents();
    
    // 使用QTimer在新线程中加载，避免阻塞UI
    QTimer::singleShot(0, this, [this, fileName, progressDialog]() {
        loadPointCloudInThread(fileName);
        progressDialog->close();
        progressDialog->deleteLater();
    });
}

void MainWindow::loadPointCloudInThread(const QString& fileName)
{
    // 加载点云数据
    std::vector<Point3D> points = PointCloudLoader::loadPointCloudFile(fileName);
    
    // 使用信号槽机制将结果传递回主线程
    QMetaObject::invokeMethod(this, "onPointCloudLoaded", Qt::QueuedConnection,
                              Q_ARG(std::vector<Point3D>, points),
                              Q_ARG(QString, fileName));
}

void MainWindow::onPointCloudLoaded(const std::vector<Point3D>& points, const QString& fileName)
{
    if (!points.empty()) {
        // 检查是否需要采样
        bool needsSampling = points.size() > MAX_POINTS_FOR_DISPLAY;
        std::vector<Point3D> displayPoints = points;
        
        if (needsSampling) {
            QMessageBox::StandardButton reply = QMessageBox::question(this, 
                tr("大型点云文件"),
                tr("此点云文件包含 %1 个点，这可能会影响显示性能。\n\n"
                   "是否进行采样以提高性能？\n"
                   "• 是：显示采样后的 %2 个点\n"
                   "• 否：显示全部点（可能较慢）")
                   .arg(points.size()).arg(MAX_POINTS_FOR_DISPLAY),
                QMessageBox::Yes | QMessageBox::No,
                QMessageBox::Yes);
            
            if (reply == QMessageBox::Yes) {
                displayPoints = samplePointCloud(points, MAX_POINTS_FOR_DISPLAY);
            }
        }
        
        // 保存当前点云数据（保存原始数据，不是采样后的）
        currentPointCloud = points;
        
        PointCloudViewer* viewer = new PointCloudViewer();
        viewer->setAttribute(Qt::WA_DeleteOnClose);
        QString title = tr("点云查看器 - %1").arg(QFileInfo(fileName).fileName());
        if (needsSampling && displayPoints.size() < points.size()) {
            title += tr(" (采样显示 %1/%2 点)").arg(displayPoints.size()).arg(points.size());
        }
        viewer->setWindowTitle(title);
        viewer->resize(800, 600);
        viewer->setPointCloud(displayPoints);
        viewer->show();
        
        // Update status bar
        QString statusMessage = tr("成功加载点云文件：%1 (%2 个点)").arg(QFileInfo(fileName).fileName()).arg(points.size());
        if (needsSampling && displayPoints.size() < points.size()) {
            statusMessage += tr(" [采样显示 %1 点]").arg(displayPoints.size());
        }
        statusBar()->showMessage(statusMessage, 5000);
    } else {
        // 检查是否是压缩格式的PCD文件
        if (fileName.toLower().endsWith(".pcd")) {
            QMessageBox::information(this, tr("点云文件格式提示"), 
                tr("无法加载此PCD文件。\n\n"
                   "可能原因：\n"
                   "1. 文件使用了binary_compressed格式\n"
                   "2. 文件损坏或格式不支持\n\n"
                   "建议解决方案：\n"
                   "• 使用PCL工具转换格式：\n"
                   "  pcl_convert_pcd_ascii_binary input.pcd output.pcd 1\n"
                   "• 或转换为ASCII格式：\n"
                   "  pcl_convert_pcd_ascii_binary input.pcd output.pcd 0\n"
                   "• 使用CloudCompare等工具转换\n\n"
                   "详细信息请查看控制台输出。"));
        } else {
            QMessageBox::warning(this, tr("错误"), 
                tr("无法加载点云文件或文件为空\n文件路径: %1").arg(fileName));
        }
    }
}

std::vector<Point3D> MainWindow::samplePointCloud(const std::vector<Point3D>& points, int maxPoints)
{
    if (static_cast<int>(points.size()) <= maxPoints) {
        return points; // 不需要采样
    }
    
    std::vector<Point3D> sampledPoints;
    sampledPoints.reserve(maxPoints);
    
    // 计算采样步长
    double step = static_cast<double>(points.size()) / maxPoints;
    
    for (int i = 0; i < maxPoints; ++i) {
        int index = static_cast<int>(i * step);
        if (index < static_cast<int>(points.size())) {
            sampledPoints.push_back(points[index]);
        }
    }
    
    return sampledPoints;
}

void MainWindow::openWireframeWindow()
{
    if (currentPointCloud.empty()) {
        QMessageBox::warning(this, tr("警告"), 
            tr("请先加载点云数据！\n\n"
               "点击\"打开点云文件\"按钮加载点云数据后，再使用建筑物提取工具。"));
        return;
    }
    
    // 如果线框窗口不存在，创建它
    if (!wireframeWindow) {
        wireframeWindow = new WireframeWindow(this);
        wireframeWindow->setAttribute(Qt::WA_DeleteOnClose);
        
        // 设置窗口关闭时的清理
        connect(wireframeWindow, &WireframeWindow::destroyed, this, [this]() {
            wireframeWindow = nullptr;
        });
    }
    
    // 设置点云数据（对大型点云进行采样）
    std::vector<Point3D> extractionPoints = currentPointCloud;
    if (currentPointCloud.size() > MAX_POINTS_FOR_EXTRACTION) {
        extractionPoints = samplePointCloud(currentPointCloud, MAX_POINTS_FOR_EXTRACTION);
    }
    wireframeWindow->setPointCloud(extractionPoints);
    
    // 显示窗口
    wireframeWindow->show();
    wireframeWindow->raise();
    wireframeWindow->activateWindow();
    
    QString statusMessage = tr("建筑物提取工具已打开");
    if (extractionPoints.size() < currentPointCloud.size()) {
        statusMessage += tr(" (采样 %1/%2 点用于提取)").arg(extractionPoints.size()).arg(currentPointCloud.size());
    }
    statusBar()->showMessage(statusMessage, 3000);
}
