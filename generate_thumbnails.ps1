# Thumbnail generation script

$videoDir = "c:/network_server/public/videos"
$thumbnailDir = "c:/network_server/public/thumbnails"

# Create thumbnail directory if not exists
if (!(Test-Path $thumbnailDir)) {
    New-Item -ItemType Directory -Path $thumbnailDir | Out-Null
}

# Get all video files
$videos = Get-ChildItem -Path $videoDir -Filter "*.mp4"

Write-Host "Found $($videos.Count) video files" -ForegroundColor Cyan

foreach ($video in $videos) {
    $videoPath = $video.FullName
    $baseName = [System.IO.Path]::GetFileNameWithoutExtension($video.Name)
    $thumbnailPath = Join-Path $thumbnailDir "$baseName.jpg"

    Write-Host "`nProcessing: $($video.Name)" -ForegroundColor Yellow

    # Generate thumbnail at 10 seconds
    $ffmpegArgs = @(
        "-i", $videoPath,
        "-ss", "10",
        "-vframes", "1",
        "-vf", "scale=320:-1",
        "-y",
        $thumbnailPath
    )

    try {
        $process = Start-Process -FilePath "ffmpeg" -ArgumentList $ffmpegArgs -Wait -PassThru -NoNewWindow -RedirectStandardError "c:/network_server/ffmpeg_error.log"

        if ($process.ExitCode -eq 0 -and (Test-Path $thumbnailPath)) {
            Write-Host "  ✓ Thumbnail created: $thumbnailPath" -ForegroundColor Green

            # Get video duration
            $ffprobeArgs = @(
                "-v", "error",
                "-show_entries", "format=duration",
                "-of", "default=noprint_wrappers=1:nokey=1",
                $videoPath
            )

            $duration = & ffprobe $ffprobeArgs 2>$null
            $durationInt = [math]::Floor([double]$duration)
            Write-Host "  Duration: $durationInt seconds" -ForegroundColor Gray
        } else {
            Write-Host "  ✗ Failed to create thumbnail" -ForegroundColor Red
        }
    } catch {
        Write-Host "  ✗ Error: $_" -ForegroundColor Red
    }
}

Write-Host "`nDone!" -ForegroundColor Green
