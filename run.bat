@echo off
echo Starting OTT Server...
cd /d "%~dp0"

if not exist env.conf (
    echo Setting up environment...
    call setup_env.bat quiet
)

for /f "tokens=1,2 delims==" %%a in (env.conf) do set "%%a=%%b"

set "PATH=%GCC_BIN%;%MYSQL_BIN%;%PATH%"

echo Starting MySQL...
start "" "%MYSQL_BIN%\mysqld.exe" --datadir="%MYSQL_DATA%" --console

timeout /t 3 > nul

if not exist bin\ott_server.exe (
    echo Building server...
    mingw32-make
)

REM Copy MySQL DLL if not exists
if not exist bin\libmysql.dll (
    echo Copying MySQL DLL...
    copy "%MYSQL_LIB%\libmysql.dll" bin\ > nul
)

echo Starting OTT Server...
cd bin
ott_server.exe
pause
