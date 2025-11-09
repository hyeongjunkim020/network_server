@echo off
REM ======================================
REM OTT Streaming Server - Auto Setup & Run
REM ======================================
echo.
echo ======================================
echo   OTT Streaming Server
echo ======================================
echo.

cd /d "%~dp0"

REM ======================================
REM Step 1: Auto-detect and setup environment
REM ======================================
if not exist "env.conf" (
    echo [1/5] Detecting environment...
    echo.

    REM Detect GCC
    set "GCC_BIN="
    where gcc >nul 2>&1
    if %errorlevel% equ 0 (
        for /f "delims=" %%i in ('where gcc') do (
            set "GCC_PATH=%%i"
            goto :gcc_found_path
        )
    )
    :gcc_found_path
    if defined GCC_PATH (
        for %%i in ("%GCC_PATH%") do set "GCC_BIN=%%~dpi"
        set "GCC_BIN=!GCC_BIN:~0,-1!"
    ) else if exist "C:\mingw64\bin\gcc.exe" (
        set "GCC_BIN=C:\mingw64\bin"
    ) else if exist "C:\MinGW\bin\gcc.exe" (
        set "GCC_BIN=C:\MinGW\bin"
    ) else (
        echo [ERROR] GCC not found! Please install MinGW-w64.
        echo Download: https://github.com/niXman/mingw-builds-binaries/releases
        pause
        exit /b 1
    )

    REM Detect MySQL
    set "MYSQL_BIN="
    set "MYSQL_LIB="
    set "MYSQL_INCLUDE="

    if exist "C:\Program Files\MySQL\MySQL Server 8.4\bin\mysql.exe" (
        set "MYSQL_BIN=C:\Program Files\MySQL\MySQL Server 8.4\bin"
        set "MYSQL_LIB=C:\Program Files\MySQL\MySQL Server 8.4\lib"
        set "MYSQL_INCLUDE=C:\Program Files\MySQL\MySQL Server 8.4\include"
    ) else if exist "C:\Program Files\MySQL\MySQL Server 8.0\bin\mysql.exe" (
        set "MYSQL_BIN=C:\Program Files\MySQL\MySQL Server 8.0\bin"
        set "MYSQL_LIB=C:\Program Files\MySQL\MySQL Server 8.0\lib"
        set "MYSQL_INCLUDE=C:\Program Files\MySQL\MySQL Server 8.0\include"
    ) else (
        echo [ERROR] MySQL not found! Please install MySQL Server.
        echo Download: https://dev.mysql.com/downloads/mysql/
        pause
        exit /b 1
    )

    REM Create env.conf
    (
        echo GCC_BIN=!GCC_BIN!
        echo MYSQL_BIN=!MYSQL_BIN!
        echo MYSQL_LIB=!MYSQL_LIB!
        echo MYSQL_INCLUDE=!MYSQL_INCLUDE!
        echo MYSQL_DATA=%CD%\mysql_data
    ) > env.conf

    echo [OK] Environment detected and saved to env.conf
    echo      GCC: !GCC_BIN!
    echo      MySQL: !MYSQL_BIN!
    echo.
)

REM ======================================
REM Step 2: Load environment
REM ======================================
setlocal enabledelayedexpansion
for /f "tokens=1,2 delims==" %%a in (env.conf) do set "%%a=%%b"
set "PATH=%GCC_BIN%;%MYSQL_BIN%;%PATH%"

REM ======================================
REM Step 3: Create directories
REM ======================================
if not exist "bin" mkdir bin
if not exist "build" mkdir build
if not exist "public\videos" mkdir "public\videos"

REM ======================================
REM Step 4: Build server if needed
REM ======================================
if not exist "bin\ott_server.exe" (
    echo [2/5] Building server...
    echo.
    mingw32-make
    if errorlevel 1 (
        echo.
        echo [ERROR] Build failed!
        pause
        exit /b 1
    )
    echo.
    echo [OK] Build successful!
    echo.
) else (
    echo [2/5] Server already built (bin\ott_server.exe exists)
    echo.
)

REM ======================================
REM Step 5: Copy MySQL DLL
REM ======================================
if not exist "bin\libmysql.dll" (
    echo [3/5] Copying MySQL DLL...
    copy "%MYSQL_LIB%\libmysql.dll" bin\ > nul
    if errorlevel 1 (
        echo [WARNING] Could not copy MySQL DLL. Server may not start.
    ) else (
        echo [OK] MySQL DLL copied
    )
    echo.
)

REM ======================================
REM Step 6: Start MySQL
REM ======================================
echo [4/5] Starting MySQL Server...
echo.

REM Check if MySQL is already running
tasklist /FI "IMAGENAME eq mysqld.exe" 2>NUL | find /I /N "mysqld.exe">NUL
if "%ERRORLEVEL%"=="0" (
    echo [OK] MySQL is already running
) else (
    start "" "%MYSQL_BIN%\mysqld.exe" --console
    timeout /t 3 > nul
    echo [OK] MySQL started
)
echo.

REM ======================================
REM Step 7: Start OTT Server
REM ======================================
echo [5/5] Starting OTT Server...
echo.
echo ======================================
echo   Server starting...
echo   URL: http://localhost:8080
echo   Press Ctrl+C to stop
echo ======================================
echo.

cd bin
ott_server.exe

REM Cleanup on exit
cd ..
echo.
echo Server stopped.
pause
