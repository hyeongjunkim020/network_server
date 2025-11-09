@echo off
echo ========================================
echo OTT Streaming - Thumbnail Generator
echo ========================================
echo.

REM Check if FFmpeg is installed
where ffmpeg >nul 2>&1
if errorlevel 1 (
    echo [ERROR] FFmpeg is not installed or not in PATH
    echo.
    echo Please install FFmpeg:
    echo 1. Download from: https://www.gyan.dev/ffmpeg/builds/
    echo 2. Extract to C:\ffmpeg
    echo 3. Add C:\ffmpeg\bin to system PATH
    echo.
    pause
    exit /b 1
)

echo [OK] FFmpeg found
echo.

set VIDEO_DIR=public\videos
set THUMB_DIR=public\thumbnails

REM Create thumbnails directory if it doesn't exist
if not exist "%THUMB_DIR%" (
    echo Creating thumbnails directory...
    mkdir "%THUMB_DIR%"
)

echo [1/2] Scanning for video files...
echo.

set count=0

REM Process all MP4 files in the videos directory
for %%F in ("%VIDEO_DIR%\*.mp4") do (
    set /a count+=1
    echo Processing: %%~nF.mp4

    REM Get filename without extension
    set "filename=%%~nF"

    REM Generate thumbnail at 1 second mark
    ffmpeg -i "%%F" -ss 00:00:01 -vframes 1 -vf "scale=640:-1" "%THUMB_DIR%\!filename!.jpg" -y >nul 2>&1

    if errorlevel 1 (
        echo [FAIL] Failed to generate thumbnail for %%~nF.mp4
    ) else (
        echo [OK] Generated: !filename!.jpg
    )
    echo.
)

echo.
echo ========================================
echo Thumbnail Generation Complete!
echo ========================================
echo.
echo Total videos processed: %count%
echo Thumbnails saved in: %THUMB_DIR%
echo.

pause
