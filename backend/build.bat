@echo off
REM Simple build script for Windows
REM Usage: build.bat [dev|release] [clean]

set BUILD_TYPE=%1
if "%BUILD_TYPE%"=="" set BUILD_TYPE=dev

set CLEAN=%2

REM Check if CMake is installed
where cmake >nul 2>nul
if %errorlevel% neq 0 (
    echo [Error] CMake is not installed or not in PATH
    echo Please install CMake from https://cmake.org/download/
    exit /b 1
)

REM Set the preset based on build type
if "%BUILD_TYPE%"=="dev" (
    set PRESET=dev-windows
    set BUILD_DIR=build\dev-windows
    set CONFIG=Debug
) else if "%BUILD_TYPE%"=="release" (
    set PRESET=release-windows
    set BUILD_DIR=build\release-windows
    set CONFIG=Release
) else (
    echo [Error] Unknown build type: %BUILD_TYPE%
    echo Usage: build.bat [dev^|release] [clean]
    exit /b 1
)

REM Clean if requested
if "%CLEAN%"=="clean" (
    echo [Cleaning] Removing %BUILD_DIR%...
    if exist %BUILD_DIR% rd /s /q %BUILD_DIR%
)

REM Configure with CMake
echo [Configure] Using preset: %PRESET%
cmake --preset %PRESET% >nul 2>&1
if %errorlevel% neq 0 (
    echo [Configure] Preset failed, using fallback...
    if not exist %BUILD_DIR% mkdir %BUILD_DIR%
    cd %BUILD_DIR%
    cmake -DCMAKE_BUILD_TYPE=%CONFIG% ..\.. >nul 2>&1
    cd ..\..
)

REM Build
echo [Build] Building %BUILD_TYPE% configuration...
cmake --build %BUILD_DIR% --config %CONFIG%
if %errorlevel% neq 0 (
    echo [Error] Build failed!
    exit /b 1
)

echo.
echo ============================================
echo Build completed successfully!
echo Executable: %BUILD_DIR%\%CONFIG%\ott_server.exe
echo ============================================