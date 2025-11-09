@echo off
REM ======================================
REM OTT Streaming Server - Quick Start
REM ======================================
REM
REM This script will automatically:
REM 1. Check system requirements
REM 2. Detect your environment
REM 3. Build the project
REM 4. Start the server
REM
REM For manual setup, see SETUP_GUIDE.md
REM ======================================

echo.
echo ======================================
echo   OTT Streaming Server
echo   Quick Start Wizard
echo ======================================
echo.
echo This wizard will set up and start your OTT server.
echo.
pause

REM ======================================
REM Step 1: Check Requirements
REM ======================================
echo.
echo [Step 1/4] Checking system requirements...
echo.

call check_requirements.bat

if errorlevel 1 (
    echo.
    echo Setup cannot continue due to missing requirements.
    echo Please install the missing components and run this script again.
    echo.
    pause
    exit /b 1
)

REM ======================================
REM Step 2: Detect Environment
REM ======================================
echo.
echo ======================================
echo [Step 2/4] Detecting your environment...
echo ======================================
echo.

if not exist "env.conf" (
    echo Running environment detection...
    call setup_env.bat

    if errorlevel 1 (
        echo.
        echo Environment detection failed.
        echo.
        pause
        exit /b 1
    )
) else (
    echo Environment already configured.
    echo To reconfigure, delete env.conf and run this script again.
)

echo.
pause

REM ======================================
REM Step 3: Build Project
REM ======================================
echo.
echo ======================================
echo [Step 3/4] Building the project...
echo ======================================
echo.

REM Load environment
for /f "tokens=1,2 delims==" %%a in (env.conf) do (
    set "%%a=%%b"
)

set "PATH=%GCC_BIN%;%MYSQL_BIN%;%PATH%"

echo Building with MinGW Make...
mingw32-make clean
mingw32-make

if errorlevel 1 (
    echo.
    echo Build failed!
    echo Please check the error messages above.
    echo.
    pause
    exit /b 1
)

echo.
echo Build successful!
pause

REM ======================================
REM Step 4: Start Server
REM ======================================
echo.
echo ======================================
echo [Step 4/4] Starting the server...
echo ======================================
echo.
echo The server will start in a moment.
echo.
echo Server URL: http://localhost:8080
echo.
echo Press Ctrl+C to stop the server when done.
echo.
pause

call run.bat
