@echo off
echo PCD文件转换工具
echo ================
echo.

REM 检查是否存在Qt编译环境
where qmake >nul 2>nul
if %errorlevel% neq 0 (
    echo 错误: 未找到Qt编译环境
    echo 请确保Qt已安装并且qmake在PATH中
    pause
    exit /b 1
)

echo 编译转换工具...
qmake -project "QT += core" "CONFIG += console" "TARGET = pcd_converter" "SOURCES = pcd_converter_tool.cpp pcdconverter.cpp"
qmake
make

if exist pcd_converter.exe (
    echo.
    echo 运行转换工具...
    pcd_converter.exe
) else (
    echo 编译失败，请检查错误信息
)

echo.
pause