@echo off
REM ============================================
REM Simple backend build script
REM Usage: build.bat [dev|release] [clean] [cmake_options]
REM Example: build.bat dev "" -DENABLE_QUIC=ON
REM ============================================

setlocal

REM 1) Parse arguments
set "BUILD_TYPE=%~1"
if "%BUILD_TYPE%"=="" set "BUILD_TYPE=dev"

set "CLEAN=%~2"
set "CMAKE_OPTS=%~3"

REM Enable QUIC by default
if "%CMAKE_OPTS%"=="" set "CMAKE_OPTS=-DENABLE_QUIC=ON"

echo [Info] BUILD_TYPE  = %BUILD_TYPE%
echo [Info] CLEAN       = %CLEAN%
echo [Info] CMAKE_OPTS  = %CMAKE_OPTS%

REM 2) Check CMake
where cmake >nul 2>nul
if errorlevel 1 (
    echo [Error] CMake is not installed or not in PATH.
    echo         Install from https://cmake.org/download/ and try again.
    exit /b 1
)

REM 3) Decide build dir / config
if /I "%BUILD_TYPE%"=="dev" (
    set "BUILD_DIR=build\dev-windows"
    set "CONFIG=Debug"
) else if /I "%BUILD_TYPE%"=="release" (
    set "BUILD_DIR=build\release-windows"
    set "CONFIG=Release"
) else (
    echo [Error] Unknown build type: %BUILD_TYPE%
    echo Usage: build.bat [dev^|release] [clean]
    exit /b 1
)

REM 4) Clean if requested
if /I "%CLEAN%"=="clean" (
    echo [Cleaning] Removing "%BUILD_DIR%" ...
    if exist "%BUILD_DIR%" rd /s /q "%BUILD_DIR%"
)

REM 5) Configure CMake (force MSVC + vcpkg toolchain)
if not exist "%BUILD_DIR%" mkdir "%BUILD_DIR%"

echo [Configure] Source = .
echo [Configure] Build  = %BUILD_DIR%
echo [Configure] Config = %CONFIG%

cmake -S . -B "%BUILD_DIR%" ^
  -G "Visual Studio 17 2022" -A x64 ^
  -DCMAKE_TOOLCHAIN_FILE=C:/vcpkg/scripts/buildsystems/vcpkg.cmake ^
  -DCMAKE_BUILD_TYPE=%CONFIG% ^
  %CMAKE_OPTS%
if errorlevel 1 (
    echo [Error] CMake configure failed.
    exit /b 1
)

REM 6) Build
echo [Build] Building %BUILD_TYPE% configuration...
cmake --build "%BUILD_DIR%" --config %CONFIG%
if errorlevel 1 (
    echo [Error] Build failed!
    exit /b 1
)

echo.
echo ============================================
echo Build completed successfully!
echo Executable: %BUILD_DIR%\%CONFIG%\ott_server.exe
echo ============================================

endlocal
exit /b 0
