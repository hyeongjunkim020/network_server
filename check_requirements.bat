@echo off
REM ======================================
REM System Requirements Checker
REM ======================================

echo ======================================
echo OTT Streaming Server
echo System Requirements Check
echo ======================================
echo.

set "ALL_OK=1"

REM ======================================
REM Check 1: GCC (MinGW)
REM ======================================
echo [1/5] Checking GCC (MinGW)...

where gcc >nul 2>&1
if %errorlevel% equ 0 (
    for /f "delims=" %%i in ('gcc --version ^| findstr /r "gcc"') do (
        echo   [OK] %%i
        goto :gcc_ok
    )
)

REM Check common locations
if exist "C:\mingw64\bin\gcc.exe" (
    echo   [OK] Found at C:\mingw64\bin\gcc.exe
    goto :gcc_ok
)
if exist "C:\MinGW\bin\gcc.exe" (
    echo   [OK] Found at C:\MinGW\bin\gcc.exe
    goto :gcc_ok
)

echo   [FAIL] GCC not found!
echo   Please install MinGW-w64 from:
echo   https://github.com/niXman/mingw-builds-binaries/releases
set "ALL_OK=0"
goto :check_mysql

:gcc_ok

REM ======================================
REM Check 2: MySQL
REM ======================================
:check_mysql
echo [2/5] Checking MySQL...

where mysql >nul 2>&1
if %errorlevel% equ 0 (
    for /f "delims=" %%i in ('mysql --version') do (
        echo   [OK] %%i
        goto :mysql_ok
    )
)

REM Check common locations
for /d %%i in ("C:\Program Files\MySQL\MySQL Server *") do (
    if exist "%%i\bin\mysql.exe" (
        echo   [OK] Found at %%i
        goto :mysql_ok
    )
)

echo   [FAIL] MySQL not found!
echo   Please install MySQL from:
echo   https://dev.mysql.com/downloads/mysql/
set "ALL_OK=0"
goto :check_make

:mysql_ok

REM ======================================
REM Check 3: Make (MinGW32-make)
REM ======================================
:check_make
echo [3/5] Checking Make utility...

where mingw32-make >nul 2>&1
if %errorlevel% equ 0 (
    echo   [OK] mingw32-make found
    goto :make_ok
)

where make >nul 2>&1
if %errorlevel% equ 0 (
    echo   [OK] make found
    goto :make_ok
)

REM Check in MinGW directory
if exist "C:\mingw64\bin\mingw32-make.exe" (
    echo   [OK] mingw32-make found at C:\mingw64\bin
    goto :make_ok
)

echo   [WARNING] Make utility not in PATH
echo   If GCC is installed, make should be available
echo   This might still work if make is in the same directory as GCC

:make_ok

REM ======================================
REM Check 4: Project Structure
REM ======================================
echo [4/5] Checking project structure...

set "STRUCTURE_OK=1"

if not exist "server" (
    echo   [FAIL] Missing 'server' directory
    set "STRUCTURE_OK=0"
)
if not exist "config" (
    echo   [FAIL] Missing 'config' directory
    set "STRUCTURE_OK=0"
)
if not exist "public" (
    echo   [FAIL] Missing 'public' directory
    set "STRUCTURE_OK=0"
)
if not exist "Makefile" (
    echo   [FAIL] Missing 'Makefile'
    set "STRUCTURE_OK=0"
)

if "%STRUCTURE_OK%"=="1" (
    echo   [OK] Project structure complete
) else (
    set "ALL_OK=0"
)

REM ======================================
REM Check 5: Database Setup
REM ======================================
echo [5/5] Checking database setup...

if exist "database\init.sql" (
    echo   [OK] Database initialization script found
) else (
    echo   [WARNING] init.sql not found
    echo   You may need to manually set up the database
)

echo.
echo ======================================
if "%ALL_OK%"=="1" (
    echo Result: ALL CHECKS PASSED!
    echo ======================================
    echo.
    echo Next steps:
    echo   1. Run: setup_env.bat    ^(detect your environment^)
    echo   2. Run: run.bat          ^(build and start server^)
    echo.
    echo Or manually:
    echo   1. Run: setup_env.bat
    echo   2. Run: mingw32-make     ^(build only^)
    echo   3. Run: run.bat          ^(run server^)
) else (
    echo Result: SOME CHECKS FAILED
    echo ======================================
    echo Please install missing components before proceeding.
)
echo.

pause
