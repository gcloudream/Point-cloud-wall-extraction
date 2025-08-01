#include <QCoreApplication>
#include <QDebug>
#include <QDir>
#include "pcdconverter.h"

int main()
{
    qDebug() << "测试PCD转换器...";
    
    // 测试data目录中的1.pcd文件
    QString inputFile = "C:/Users/18438/Desktop/untitled/data/1.pcd";
    QString outputFile = "C:/Users/18438/Desktop/untitled/data/1_converted.pcd";
    
    qDebug() << "输入文件:" << inputFile;
    qDebug() << "输出文件:" << outputFile;
    
    // 首先尝试直接提取点云数据
    qDebug() << "\n正在尝试提取点云数据...";
    std::vector<Point3D> points = PCDConverter::extractPointsFromCompressed(inputFile);
    
    if (!points.empty()) {
        qDebug() << "成功提取" << points.size() << "个点";
        
        // 显示前几个点的信息
        for (int i = 0; i < std::min(5, (int)points.size()); ++i) {
            qDebug() << "点" << i << ": (" 
                     << points[i].x << "," << points[i].y << "," << points[i].z 
                     << ") RGB:(" << points[i].r << "," << points[i].g << "," << points[i].b << ")";
        }
    } else {
        qDebug() << "无法提取点云数据";
    }
    
    // 然后尝试转换为ASCII格式
    qDebug() << "\n正在尝试转换为ASCII格式...";
    bool success = PCDConverter::convertCompressedToAscii(inputFile, outputFile);
    
    if (success) {
        qDebug() << "转换成功!";
    } else {
        qDebug() << "转换失败!";
    }
    
    return 0;
}