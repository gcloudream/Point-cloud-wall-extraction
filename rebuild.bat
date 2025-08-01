@echo off
echo Cleaning and rebuilding the project...

REM Set paths
set QT_DIR=C:\Qt\6.5.3\mingw_64
set MINGW_DIR=C:\Qt\Tools\mingw1120_64
set PROJECT_DIR=C:\Users\18438\Desktop\untitled
set BUILD_DIR=%PROJECT_DIR%\build\Desktop_Qt_6_5_3_MinGW_64_bit-Release

REM Clean build directory
echo Cleaning build directory...
if exist "%BUILD_DIR%\release" rmdir /s /q "%BUILD_DIR%\release"
if exist "%BUILD_DIR%\Makefile" del "%BUILD_DIR%\Makefile"

REM Run qmake
echo Running qmake...
"%QT_DIR%\bin\qmake.exe" "%PROJECT_DIR%\untitled.pro" -spec win32-g++ "CONFIG+=release" "CONFIG+=qml_debug"

REM Build the project
echo Building project...
cd /d "%BUILD_DIR%"
mingw32-make -j4

echo Build completed!
pause