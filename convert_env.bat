@echo off
REM Convert env.conf to Makefile format

if not exist "env.conf" (
    echo Error: env.conf not found!
    exit /b 1
)

echo # Auto-generated Makefile configuration > env.conf.mk
echo # Generated from env.conf >> env.conf.mk
echo. >> env.conf.mk

for /f "tokens=1,* delims==" %%a in (env.conf) do (
    set "KEY=%%a"
    set "VALUE=%%b"
    REM Remove trailing spaces from value
    for /f "tokens=* delims= " %%x in ("!VALUE!") do set "VALUE=%%x"
    echo %%a = %%b >> env.conf.mk
)

echo Converted env.conf to env.conf.mk
