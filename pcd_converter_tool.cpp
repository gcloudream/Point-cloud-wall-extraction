#include <QCoreApplication>
#include <QDebug>
#include <QDir>
#include <iostream>
#include "pcdconverter.h"

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    
    qDebug() << "PCD文件转换工具";
    qDebug() << "================";
    
    // 检查data目录下的PCD文件
    QString dataDir = QDir::currentPath() + "/data";
    QDir dir(dataDir);
    
    if (!dir.exists()) {
        qDebug() << "错误: data目录不存在:" << dataDir;
        return 1;
    }
    
    QStringList pcdFiles = dir.entryList(QStringList() << "*.pcd", QDir::Files);
    
    if (pcdFiles.isEmpty()) {
        qDebug() << "错误: data目录中没有找到PCD文件";
        return 1;
    }
    
    qDebug() << "找到PCD文件:" << pcdFiles;
    
    // 转换每个PCD文件
    for (const QString& pcdFile : pcdFiles) {
        QString inputPath = dataDir + "/" + pcdFile;
        QString outputPath = dataDir + "/" + pcdFile.replace(".pcd", "_converted.pcd");
        
        qDebug() << "\n正在转换:" << inputPath;
        qDebug() << "输出到:" << outputPath;
        
        bool success = PCDConverter::convertCompressedToAscii(inputPath, outputPath);
        
        if (success) {
            qDebug() << "✓ 转换成功!";
        } else {
            qDebug() << "✗ 转换失败!";
        }
    }
    
    qDebug() << "\n转换完成!";
    return 0;
}