@echo off
REM ============================================
REM Backend build and run script for Windows
REM Usage: run.bat [dev|release] [cmake_options]
REM Example: run.bat dev -DENABLE_QUIC=ON
REM ============================================

setlocal

REM Parse arguments
set "BUILD_TYPE=%~1"
if "%BUILD_TYPE%"=="" set "BUILD_TYPE=dev"

set "CMAKE_OPTS=%~2"

REM Enable QUIC by default
if "%CMAKE_OPTS%"=="" set "CMAKE_OPTS=-DENABLE_QUIC=ON"

echo.
echo ============================================
echo   OTT Streaming Server - Build and Run
echo ============================================
echo.

REM Determine build directory and config
if /I "%BUILD_TYPE%"=="dev" (
    set "BUILD_DIR=build\dev-windows"
    set "CONFIG=Debug"
) else if /I "%BUILD_TYPE%"=="release" (
    set "BUILD_DIR=build\release-windows"
    set "CONFIG=Release"
) else (
    echo [Error] Unknown build type: %BUILD_TYPE%
    echo Usage: run.bat [dev^|release] [cmake_options]
    exit /b 1
)

set "EXECUTABLE=%BUILD_DIR%\%CONFIG%\ott_server.exe"

REM Always run build (CMake will skip if up-to-date)
echo [Info] Running build...
call build.bat %BUILD_TYPE% "" %CMAKE_OPTS%
if errorlevel 1 (
    echo [Error] Build failed!
    pause
    exit /b 1
)

REM Check if executable exists after build
echo [Info] Looking for: %EXECUTABLE%
if not exist "%EXECUTABLE%" (
    echo [Error] Executable not found at: %EXECUTABLE%
    echo.
    echo [Debug] Checking build directory contents:
    dir /s /b "%BUILD_DIR%\*.exe" 2>nul
    pause
    exit /b 1
)

REM Run the server
echo.
echo ============================================
echo   Starting OTT Server...
echo ============================================
echo.
echo [Info] Executable: %EXECUTABLE%
echo [Info] Working directory: %CD%
echo.
echo Press Ctrl+C to stop the server
echo.

"%EXECUTABLE%"
if errorlevel 1 (
    echo.
    echo [Error] Server exited with error code: %errorlevel%
    pause
)

endlocal
