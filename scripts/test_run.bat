@echo off
echo Testing run.bat...
echo.

cd /d "%~dp0"

REM Test if run.bat exists
if exist "run.bat" (
    echo [OK] run.bat found
) else (
    echo [ERROR] run.bat not found
    pause
    exit /b 1
)

REM Test environment detection
echo.
echo Running environment check...
call setup_env.bat quiet

if errorlevel 1 (
    echo [ERROR] Setup failed
    pause
    exit /b 1
)

echo [OK] Environment setup successful
echo.

REM Check env.conf
if exist "env.conf" (
    echo [OK] env.conf created
    type env.conf
) else (
    echo [ERROR] env.conf not created
)

echo.
pause
