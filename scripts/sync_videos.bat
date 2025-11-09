@echo off
REM Auto-sync videos in public/videos folder to database
REM This script scans public/videos folder and adds any missing videos to database

setlocal enabledelayedexpansion

echo ======================================
echo Video Database Sync Tool
echo ======================================
echo.
echo Scanning public/videos folder...
echo.

REM Create temp SQL file
echo USE ott_streaming; > sync_temp.sql

REM Count videos added
set COUNT=0

REM Scan all MP4 files in public/videos
for %%F in (public\videos\*.mp4) do (
    set FILENAME=%%~nF
    set FILEPATH=%%F
    set THUMBNAIL=public\thumbnails\!FILENAME!.jpg

    echo Checking: !FILENAME!

    REM Check if thumbnail exists, if not create it
    if not exist "!THUMBNAIL!" (
        echo   Creating thumbnail...
        ffmpeg -y -ss 5 -i "!FILEPATH!" -vframes 1 -q:v 2 "!THUMBNAIL!" 2>nul
    )

    REM Get file size
    for %%A in ("!FILEPATH!") do set FILESIZE=%%~zA

    REM Get duration
    ffprobe -v error -show_entries format=duration -of default=noprint_wrappers=1:nokey=1 "!FILEPATH!" > duration_temp.txt 2>nul
    set /p DURATION=<duration_temp.txt
    del duration_temp.txt 2>nul

    REM Round duration to integer
    for /f "tokens=1 delims=." %%a in ("!DURATION!") do set DURATION=%%a

    REM If duration is empty, set default
    if "!DURATION!"=="" set DURATION=600

    REM Check if video already exists in database
    "C:\Program Files\MySQL\MySQL Server 8.4\bin\mysql.exe" -u root -D ott_streaming -sN -e "SELECT COUNT(*) FROM videos WHERE file_path='../public/videos/!FILENAME!.mp4';" > check_temp.txt 2>nul
    set /p EXISTS=<check_temp.txt
    del check_temp.txt 2>nul

    if "!EXISTS!"=="0" (
        echo   Adding to database...
        echo INSERT IGNORE INTO videos (title, description, file_path, thumbnail_path, duration, file_size) VALUES ('!FILENAME!', 'Auto-imported video', '../public/videos/!FILENAME!.mp4', '../public/thumbnails/!FILENAME!.jpg', !DURATION!, !FILESIZE!); >> sync_temp.sql
        set /a COUNT+=1
    ) else (
        echo   Already in database
    )
    echo.
)

REM Execute SQL if any videos were added
if %COUNT% GTR 0 (
    echo ======================================
    echo Adding %COUNT% new video(s) to database...
    echo ======================================
    "C:\Program Files\MySQL\MySQL Server 8.4\bin\mysql.exe" -u root < sync_temp.sql
    echo.
    echo Success! %COUNT% video(s) added.
) else (
    echo No new videos to add.
)

del sync_temp.sql 2>nul

echo.
echo ======================================
echo Current videos in database:
echo ======================================
"C:\Program Files\MySQL\MySQL Server 8.4\bin\mysql.exe" -u root -D ott_streaming -e "SELECT video_id, title, duration FROM videos ORDER BY video_id;"

echo.
pause
