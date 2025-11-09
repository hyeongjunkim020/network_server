@echo off
REM Video Upload Helper Script
REM Usage: add_video.bat "video_file.mp4" "Video Title" "Description"

setlocal enabledelayedexpansion

if "%~1"=="" (
    echo Usage: add_video.bat "video_file.mp4" "Video Title" "Description"
    echo.
    echo Example: add_video.bat "C:\Videos\myvideo.mp4" "My Video" "This is my video"
    pause
    exit /b 1
)

set VIDEO_FILE=%~1
set VIDEO_TITLE=%~2
set VIDEO_DESC=%~3

REM Check if video file exists
if not exist "%VIDEO_FILE%" (
    echo Error: Video file not found: %VIDEO_FILE%
    pause
    exit /b 1
)

REM Get filename without extension
for %%F in ("%VIDEO_FILE%") do (
    set FILENAME=%%~nF
    set FILEEXT=%%~xF
)

REM Copy video to public/videos folder
echo Copying video to public/videos folder...
copy "%VIDEO_FILE%" "public\videos\%FILENAME%%FILEEXT%"

REM Get video duration using ffprobe (if available)
echo Getting video duration...
ffprobe -v error -show_entries format=duration -of default=noprint_wrappers=1:nokey=1 "%VIDEO_FILE%" > temp_duration.txt
set /p DURATION=<temp_duration.txt
del temp_duration.txt

REM Round duration to integer
for /f "tokens=1 delims=." %%a in ("%DURATION%") do set DURATION=%%a

REM Get file size
for %%A in ("%VIDEO_FILE%") do set FILE_SIZE=%%~zA

echo.
echo Video Information:
echo   File: %FILENAME%%FILEEXT%
echo   Title: %VIDEO_TITLE%
echo   Description: %VIDEO_DESC%
echo   Duration: %DURATION% seconds
echo   Size: %FILE_SIZE% bytes
echo.

REM Generate thumbnail
echo Generating thumbnail...
ffmpeg -y -ss 5 -i "public\videos\%FILENAME%%FILEEXT%" -vframes 1 -q:v 2 "public\thumbnails\%FILENAME%.jpg" 2>nul

REM Create SQL insert statement
echo INSERT INTO videos (title, description, file_path, thumbnail_path, duration, file_size) VALUES > temp_insert.sql
echo ('%VIDEO_TITLE%', '%VIDEO_DESC%', '../public/videos/%FILENAME%%FILEEXT%', '../public/thumbnails/%FILENAME%.jpg', %DURATION%, %FILE_SIZE%); >> temp_insert.sql

REM Insert into database
echo Inserting into database...
"C:\Program Files\MySQL\MySQL Server 8.4\bin\mysql.exe" -u root --database=ott_streaming < temp_insert.sql

del temp_insert.sql

echo.
echo Video added successfully!
echo   Video path: public\videos\%FILENAME%%FILEEXT%
echo   Thumbnail path: public\thumbnails\%FILENAME%.jpg
echo.

pause
