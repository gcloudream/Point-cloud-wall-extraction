# Qt项目配置文件

QT += core widgets opengl xml printsupport

# 根据Qt版本选择
greaterThan(QT_MAJOR_VERSION, 5): QT += openglwidgets

# 根据操作系统添加OpenGL库
win32 {
    LIBS += -lopengl32 -lglu32
}

unix:!macx {
    LIBS += -lGL -lGLU
}

macx {
    LIBS += -framework OpenGL
}

CONFIG += c++17

TARGET = pointcloud_viewer
TEMPLATE = app

SOURCES += \
    main.cpp \
    mainwindow.cpp \
    pointcloudviewer.cpp \
    pointcloudloader.cpp \
    pcdconverter.cpp \
    buildingextractor.cpp \
    wireframewindow.cpp

HEADERS += \
    mainwindow.h \
    pointcloudviewer.h \
    pointcloudloader.h \
    point3d.h \
    pcdconverter.h \
    buildingextractor.h \
    wireframewindow.h

FORMS += \
    mainwindow.ui

# 如果有资源文件
# RESOURCES += resources.qrc

# 编译器警告设置
CONFIG += warn_on

# Debug配置
CONFIG(debug, debug|release) {
    DEFINES += DEBUG_BUILD
    TARGET = $$TARGET"_debug"
}

# Release配置
CONFIG(release, debug|release) {
    DEFINES += QT_NO_DEBUG_OUTPUT
}
