# Regenerate Thumbnails for Existing Videos
# This script regenerates thumbnails from the middle (50%) of each video

Write-Host "=====================================" -ForegroundColor Cyan
Write-Host "Thumbnail Regeneration Script" -ForegroundColor Cyan
Write-Host "=====================================" -ForegroundColor Cyan
Write-Host ""

# Set paths
$videosDir = "public\videos"
$thumbnailsDir = "public\thumbnails"

# Create thumbnails directory if it doesn't exist
if (-not (Test-Path $thumbnailsDir)) {
    New-Item -ItemType Directory -Path $thumbnailsDir | Out-Null
}

# Get all video files
$videoFiles = Get-ChildItem -Path $videosDir -Filter *.mp4

Write-Host "Found $($videoFiles.Count) video files" -ForegroundColor Green
Write-Host ""

$successCount = 0
$failCount = 0

foreach ($video in $videoFiles) {
    $videoPath = $video.FullName
    $baseName = [System.IO.Path]::GetFileNameWithoutExtension($video.Name)
    $thumbnailPath = Join-Path $thumbnailsDir "$baseName.jpg"

    Write-Host "Processing: $($video.Name)" -ForegroundColor Yellow

    # Get video duration using ffprobe
    $durationOutput = & ffprobe -v error -show_entries format=duration -of default=noprint_wrappers=1:nokey=1 "$videoPath" 2>&1

    if ($LASTEXITCODE -eq 0 -and $durationOutput) {
        $duration = [math]::Floor([double]$durationOutput)
        $middleTime = [math]::Floor($duration / 2)

        Write-Host "  Duration: $duration seconds" -ForegroundColor Gray
        Write-Host "  Extracting thumbnail at: $middleTime seconds (50%)" -ForegroundColor Gray

        # Generate thumbnail at middle of video
        $ffmpegOutput = & ffmpeg -y -ss $middleTime -i "$videoPath" -vframes 1 -q:v 2 "$thumbnailPath" 2>&1

        if ($LASTEXITCODE -eq 0 -and (Test-Path $thumbnailPath)) {
            $fileSize = (Get-Item $thumbnailPath).Length / 1KB
            Write-Host "  [SUCCESS] Thumbnail created: $([math]::Round($fileSize, 2)) KB" -ForegroundColor Green
            $successCount++
        } else {
            Write-Host "  [FAILED] Could not create thumbnail" -ForegroundColor Red
            $failCount++
        }
    } else {
        Write-Host "  [FAILED] Could not get video duration, using 5 seconds" -ForegroundColor Red

        # Fallback: extract at 5 seconds
        $ffmpegOutput = & ffmpeg -y -ss 5 -i "$videoPath" -vframes 1 -q:v 2 "$thumbnailPath" 2>&1

        if ($LASTEXITCODE -eq 0 -and (Test-Path $thumbnailPath)) {
            Write-Host "  [SUCCESS] Thumbnail created (fallback at 5s)" -ForegroundColor Yellow
            $successCount++
        } else {
            Write-Host "  [FAILED] Could not create thumbnail" -ForegroundColor Red
            $failCount++
        }
    }

    Write-Host ""
}

Write-Host "=====================================" -ForegroundColor Cyan
Write-Host "Regeneration Complete!" -ForegroundColor Cyan
Write-Host "=====================================" -ForegroundColor Cyan
Write-Host "Success: $successCount" -ForegroundColor Green
Write-Host "Failed: $failCount" -ForegroundColor Red
Write-Host ""

# Update database to set thumbnail paths
Write-Host "Updating database thumbnail paths..." -ForegroundColor Yellow

$mysqlPath = "C:\Program Files\MySQL\MySQL Server 8.4\bin\mysql.exe"

foreach ($video in $videoFiles) {
    $baseName = [System.IO.Path]::GetFileNameWithoutExtension($video.Name)
    $thumbnailPath = "public/thumbnails/$baseName.jpg"

    # Escape single quotes in the file name for SQL
    $escapedBaseName = $baseName -replace "'", "''"
    $escapedThumbPath = $thumbnailPath -replace "'", "''"

    # Get the video file path for matching
    $videoFilePath = "public/videos/$($video.Name)" -replace "'", "''"

    $query = "USE ott_streaming; UPDATE videos SET thumbnail_path='$escapedThumbPath' WHERE file_path='$videoFilePath';"

    & $mysqlPath -u root -e $query 2>&1 | Out-Null
}

Write-Host "[SUCCESS] Database updated with new thumbnail paths" -ForegroundColor Green
Write-Host ""

# Show final database state
Write-Host "Current videos with thumbnails:" -ForegroundColor Cyan
$query = "USE ott_streaming; SELECT video_id, title, LEFT(thumbnail_path, 50) as thumbnail FROM videos WHERE video_id >= 20 ORDER BY video_id;"
& $mysqlPath -u root -e $query

Write-Host ""
Write-Host "Press any key to exit..."
$null = $Host.UI.RawUI.ReadKey("NoEcho,IncludeKeyDown")
