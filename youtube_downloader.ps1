# YouTube Video Downloader for OTT Streaming
param(
    [Parameter(Mandatory=$true)]
    [string]$VideoUrl
)

[Console]::OutputEncoding = [System.Text.Encoding]::UTF8

Write-Host ""
Write-Host "=====================================" -ForegroundColor Cyan
Write-Host "  YouTube Video Downloader" -ForegroundColor Cyan
Write-Host "=====================================" -ForegroundColor Cyan
Write-Host ""

# Set working directory
Set-Location $PSScriptRoot

# Configuration
$MYSQL_BIN = "C:\Program Files\MySQL\MySQL Server 8.4\bin"
$ytdlpPath = "yt-dlp.exe"
$ytdlpUrl = "https://github.com/yt-dlp/yt-dlp/releases/latest/download/yt-dlp.exe"

# Step 1: Check/Download yt-dlp
Write-Host "[1/4] Checking yt-dlp..." -ForegroundColor Yellow
if (-not (Test-Path $ytdlpPath)) {
    Write-Host "    yt-dlp not found. Downloading..." -ForegroundColor Gray
    try {
        Invoke-WebRequest -Uri $ytdlpUrl -OutFile $ytdlpPath -UseBasicParsing
        Write-Host "    ✓ Download complete!" -ForegroundColor Green
    } catch {
        Write-Host "    ✗ Failed to download yt-dlp" -ForegroundColor Red
        Write-Host "    Error: $_" -ForegroundColor Red
        Read-Host "Press Enter to exit"
        exit 1
    }
} else {
    Write-Host "    ✓ Found yt-dlp" -ForegroundColor Green
}

# Step 2: Create directories
Write-Host ""
Write-Host "[2/4] Creating directories..." -ForegroundColor Yellow
if (-not (Test-Path "public\videos")) {
    New-Item -ItemType Directory -Path "public\videos" -Force | Out-Null
}
if (-not (Test-Path "public\thumbnails")) {
    New-Item -ItemType Directory -Path "public\thumbnails" -Force | Out-Null
}
Write-Host "    ✓ Directories ready" -ForegroundColor Green

# Step 3: Extract video ID from URL
Write-Host ""
Write-Host "[3/4] Parsing video URL..." -ForegroundColor Yellow
try {
    if ($VideoUrl -match '[?&]v=([^&]+)') {
        $videoId = $matches[1]
    } elseif ($VideoUrl -match 'youtu\.be/([^?]+)') {
        $videoId = $matches[1]
    } else {
        throw "Could not extract video ID from URL"
    }

    $safeTitle = "youtube_$videoId"
    Write-Host "    Video ID: $videoId" -ForegroundColor Cyan
    Write-Host "    Filename: $safeTitle" -ForegroundColor Cyan
    Write-Host "    ✓ URL parsed" -ForegroundColor Green
} catch {
    Write-Host "    ✗ Invalid YouTube URL" -ForegroundColor Red
    Write-Host "    Error: $_" -ForegroundColor Red
    Read-Host "Press Enter to exit"
    exit 1
}

# Step 4: Download video (ignore warnings)
Write-Host ""
Write-Host "[4/4] Downloading video..." -ForegroundColor Yellow
Write-Host "    This may take several minutes depending on video length" -ForegroundColor Gray
Write-Host "    Please wait..." -ForegroundColor Gray
Write-Host ""

$videoPath = "public\videos\$safeTitle.mp4"
$thumbPath = "public\thumbnails\$safeTitle.jpg"

# Download with progress
& ".\$ytdlpPath" `
    --format "best[height<=1080][ext=mp4]/best[height<=1080]/best" `
    --merge-output-format mp4 `
    --output "$videoPath" `
    --write-thumbnail `
    --convert-thumbnails jpg `
    --no-playlist `
    --no-check-certificates `
    --user-agent "Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36" `
    "$VideoUrl"

if (-not (Test-Path $videoPath)) {
    Write-Host ""
    Write-Host "    ✗ Download failed - video file not found" -ForegroundColor Red
    Write-Host ""
    Write-Host "Possible solutions:" -ForegroundColor Yellow
    Write-Host "  1. Check your internet connection" -ForegroundColor Gray
    Write-Host "  2. Try a different video URL" -ForegroundColor Gray
    Write-Host "  3. Update yt-dlp: yt-dlp -U" -ForegroundColor Gray
    Write-Host ""
    Read-Host "Press Enter to exit"
    exit 1
}

Write-Host ""
Write-Host "    ✓ Video downloaded successfully!" -ForegroundColor Green

# Move thumbnail
$tempThumb = "public\videos\$safeTitle.jpg"
if (Test-Path $tempThumb) {
    Move-Item -Path $tempThumb -Destination $thumbPath -Force
    Write-Host "    ✓ Thumbnail saved!" -ForegroundColor Green
}

# Get file info
$fileSize = (Get-Item $videoPath).Length
$fileSizeMB = [math]::Round($fileSize / 1MB, 2)

# Try to get duration from video file (optional)
Write-Host ""
Write-Host "Getting video information..." -ForegroundColor Yellow
$duration = 0

try {
    $durationOutput = & ".\$ytdlpPath" --skip-download --print "%(duration)s" "$VideoUrl" 2>$null | Select-Object -First 1
    if ($durationOutput -match '^\d+$') {
        $duration = [int]$durationOutput
        Write-Host "    Duration: $duration seconds" -ForegroundColor Cyan
    }
} catch {
    Write-Host "    ! Could not get duration (not critical)" -ForegroundColor Yellow
}

# Register in database
Write-Host ""
Write-Host "Registering in database..." -ForegroundColor Yellow

$dbFilePath = "public/videos/$safeTitle.mp4"
$dbThumbPath = "public/thumbnails/$safeTitle.jpg"

$sqlTitle = $safeTitle -replace "'", "''"
$sqlDesc = "YouTube Video (ID: $videoId)" -replace "'", "''"

$sqlInsert = "INSERT INTO videos (title, description, file_path, thumbnail_path, duration, file_size) VALUES ('$sqlTitle', '$sqlDesc', '$dbFilePath', '$dbThumbPath', $duration, $fileSize);"

$mysqlExe = "$MYSQL_BIN\mysql.exe"

if (-not (Test-Path $mysqlExe)) {
    Write-Host "    ! MySQL not found - skipping database registration" -ForegroundColor Yellow
    Write-Host "    Manual: Run sync_videos.ps1 later" -ForegroundColor Cyan
} else {
    $result = & "$mysqlExe" -u root --database=ott_streaming --default-character-set=utf8mb4 -e $sqlInsert 2>&1

    if ($LASTEXITCODE -eq 0) {
        Write-Host "    ✓ Database registration complete!" -ForegroundColor Green
    } else {
        Write-Host "    ! Database registration failed" -ForegroundColor Yellow
        Write-Host "    Manual: Run sync_videos.ps1 later" -ForegroundColor Cyan
    }
}

# Summary
Write-Host ""
Write-Host "=====================================" -ForegroundColor Cyan
Write-Host "  DOWNLOAD COMPLETE!" -ForegroundColor Green
Write-Host "=====================================" -ForegroundColor Cyan
Write-Host ""
Write-Host "Video Information:" -ForegroundColor White
Write-Host "  Video ID: $videoId" -ForegroundColor Cyan
Write-Host "  Filename: $safeTitle.mp4" -ForegroundColor Cyan
Write-Host "  Location: $videoPath" -ForegroundColor Cyan
Write-Host "  Size: $fileSizeMB MB" -ForegroundColor Cyan
if ($duration -gt 0) {
    $minutes = [math]::Floor($duration / 60)
    $seconds = $duration % 60
    Write-Host "  Duration: ${minutes}m ${seconds}s" -ForegroundColor Cyan
}
Write-Host ""
Write-Host "Next Steps:" -ForegroundColor White
Write-Host "  1. Open browser: http://localhost:8080/videos.html" -ForegroundColor Gray
Write-Host "  2. Refresh the page" -ForegroundColor Gray
Write-Host "  3. Your video should appear in the list!" -ForegroundColor Gray
Write-Host ""
Read-Host "Press Enter to exit"
