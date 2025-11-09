@echo off
REM YouTube Video Download and Upload Script (Interactive)
REM Just run the script and follow the prompts!

setlocal enabledelayedexpansion

echo ======================================
echo YouTube Video Downloader
echo ======================================
echo.

REM Ask for YouTube URL
set /p YOUTUBE_URL="Enter YouTube URL: "
if "%YOUTUBE_URL%"=="" (
    echo Error: URL cannot be empty
    pause
    exit /b 1
)

REM Ask for Video Title
set /p VIDEO_TITLE="Enter Video Title: "
if "%VIDEO_TITLE%"=="" (
    echo Error: Title cannot be empty
    pause
    exit /b 1
)

REM Ask for Video Description
set /p VIDEO_DESC="Enter Video Description: "

echo.
echo ======================================
echo Confirming Information:
echo ======================================
echo URL: %YOUTUBE_URL%
echo Title: %VIDEO_TITLE%
echo Description: %VIDEO_DESC%
echo ======================================
echo.

set /p CONFIRM="Is this correct? (Y/N): "
if /i not "%CONFIRM%"=="Y" (
    echo Operation cancelled
    pause
    exit /b 0
)

echo.
echo Starting download...
echo.

REM Create temp directory
if not exist "temp" mkdir temp

REM Download video using yt-dlp
echo Downloading video from YouTube...
echo This may take a few minutes depending on video size...
echo.

yt-dlp -f "bestvideo[ext=mp4]+bestaudio[ext=m4a]/best[ext=mp4]/best" --merge-output-format mp4 -o "temp/%%(title)s.%%(ext)s" %YOUTUBE_URL%

if errorlevel 1 (
    echo.
    echo Error: Failed to download video from YouTube
    echo Please check the URL and try again
    pause
    exit /b 1
)

REM Find the downloaded file
for %%F in (temp\*.mp4) do (
    set DOWNLOADED_FILE=%%F
    set FILENAME=%%~nF
)

if not defined DOWNLOADED_FILE (
    echo Error: No video file found after download
    pause
    exit /b 1
)

echo.
echo Download complete: !DOWNLOADED_FILE!
echo.

REM Copy to public/videos folder
echo Copying video to public/videos folder...
copy "!DOWNLOADED_FILE!" "public\videos\!FILENAME!.mp4"

REM Get video duration
echo Getting video duration...
ffprobe -v error -show_entries format=duration -of default=noprint_wrappers=1:nokey=1 "public\videos\!FILENAME!.mp4" > temp_duration.txt
set /p DURATION=<temp_duration.txt
del temp_duration.txt

REM Round duration to integer
for /f "tokens=1 delims=." %%a in ("!DURATION!") do set DURATION=%%a

REM Get file size
for %%A in ("public\videos\!FILENAME!.mp4") do set FILE_SIZE=%%~zA

echo.
echo Video Information:
echo   File: !FILENAME!.mp4
echo   Title: %VIDEO_TITLE%
echo   Description: %VIDEO_DESC%
echo   Duration: !DURATION! seconds
echo   Size: !FILE_SIZE! bytes
echo.

REM Generate thumbnail
echo Generating thumbnail...
ffmpeg -y -ss 5 -i "public\videos\!FILENAME!.mp4" -vframes 1 -q:v 2 "public\thumbnails\!FILENAME!.jpg" 2>nul

REM Create SQL insert statement
echo INSERT INTO videos (title, description, file_path, thumbnail_path, duration, file_size) VALUES > temp_insert.sql
echo ('%VIDEO_TITLE%', '%VIDEO_DESC%', '../public/videos/!FILENAME!.mp4', '../public/thumbnails/!FILENAME!.jpg', !DURATION!, !FILE_SIZE!); >> temp_insert.sql

REM Insert into database
echo Inserting into database...
"C:\Program Files\MySQL\MySQL Server 8.4\bin\mysql.exe" -u root --database=ott_streaming < temp_insert.sql

del temp_insert.sql

REM Clean up temp folder
echo.
echo Cleaning up temporary files...
del "!DOWNLOADED_FILE!"

echo.
echo ======================================
echo Video added successfully!
echo ======================================
echo   Video path: public\videos\!FILENAME!.mp4
echo   Thumbnail path: public\thumbnails\!FILENAME!.jpg
echo.

pause
