#!/bin/bash

# HTTP 206 Range Request Test Script
# OTT Streaming Server Range 요청 테스트

echo "🧪 HTTP 206 Range Request Testing"
echo "=================================="

# 서버 URL
BASE_URL="http://localhost:8080"

# 테스트 파일 생성 (10MB 크기)
echo ""
echo "📦 Creating test video file..."
TEST_FILE="public/videos/test_range.mp4"

# 디렉토리 생성
mkdir -p public/videos

if [ ! -f "$TEST_FILE" ]; then
    # FFmpeg로 테스트 비디오 생성 (간단한 테스트 패턴 비디오)
    ffmpeg -f lavfi -i testsrc=duration=10:size=640x480:rate=30 \
           -f lavfi -i sine=frequency=1000:duration=10 \
           -vcodec libx264 -pix_fmt yuv420p \
           -y "$TEST_FILE" 2>/dev/null
    echo "✅ Test video created: test_range.mp4"
else
    echo "✅ Test video already exists"
fi

# 파일 크기 확인
FILE_SIZE=$(stat -f%z "$TEST_FILE" 2>/dev/null || stat -c%s "$TEST_FILE" 2>/dev/null)
echo "📏 File size: $FILE_SIZE bytes"

echo ""
echo "🔍 Starting Range Request Tests..."
echo ""

# Test 1: Range 0-1023 (첫 1KB)
echo "Test 1: Range 0-1023 (First 1KB)"
echo "---------------------------------"
RESPONSE=$(curl -s -i -H "Range: bytes=0-1023" "$BASE_URL/public/videos/test_range.mp4" | head -20)
if echo "$RESPONSE" | grep -q "206 Partial Content"; then
    echo "✅ HTTP 206 response received"
    echo "$RESPONSE" | grep "Content-Range"
else
    echo "❌ Expected 206 but got:"
    echo "$RESPONSE" | head -1
fi

echo ""

# Test 2: Range 1024-2047 (두 번째 1KB)
echo "Test 2: Range 1024-2047 (Second 1KB)"
echo "------------------------------------"
RESPONSE=$(curl -s -i -H "Range: bytes=1024-2047" "$BASE_URL/public/videos/test_range.mp4" | head -20)
if echo "$RESPONSE" | grep -q "206 Partial Content"; then
    echo "✅ HTTP 206 response received"
    echo "$RESPONSE" | grep "Content-Range"
else
    echo "❌ Expected 206 but got:"
    echo "$RESPONSE" | head -1
fi

echo ""

# Test 3: Suffix Range (마지막 500 바이트)
echo "Test 3: Suffix Range -500 (Last 500 bytes)"
echo "------------------------------------------"
RESPONSE=$(curl -s -i -H "Range: bytes=-500" "$BASE_URL/public/videos/test_range.mp4" | head -20)
if echo "$RESPONSE" | grep -q "206 Partial Content"; then
    echo "✅ HTTP 206 response received"
    echo "$RESPONSE" | grep "Content-Range"
else
    echo "❌ Expected 206 but got:"
    echo "$RESPONSE" | head -1
fi

echo ""

# Test 4: Open-ended Range (1000부터 끝까지)
echo "Test 4: Open-ended Range 1000- (From 1000 to end)"
echo "-------------------------------------------------"
RESPONSE=$(curl -s -i -H "Range: bytes=1000-" "$BASE_URL/public/videos/test_range.mp4" | head -20)
if echo "$RESPONSE" | grep -q "206 Partial Content"; then
    echo "✅ HTTP 206 response received"
    echo "$RESPONSE" | grep "Content-Range"
else
    echo "❌ Expected 206 but got:"
    echo "$RESPONSE" | head -1
fi

echo ""

# Test 5: No Range header (전체 파일)
echo "Test 5: No Range header (Full file)"
echo "-----------------------------------"
RESPONSE=$(curl -s -i "$BASE_URL/public/videos/test_range.mp4" | head -20)
if echo "$RESPONSE" | grep -q "200 OK"; then
    echo "✅ HTTP 200 OK received"
    echo "$RESPONSE" | grep "Accept-Ranges"
    echo "$RESPONSE" | grep "Content-Length"
else
    echo "❌ Expected 200 OK but got:"
    echo "$RESPONSE" | head -1
fi

echo ""

# Test 6: Invalid Range
echo "Test 6: Invalid Range (Should get full file)"
echo "--------------------------------------------"
RESPONSE=$(curl -s -i -H "Range: invalid-range" "$BASE_URL/public/videos/test_range.mp4" | head -20)
if echo "$RESPONSE" | grep -q "200 OK"; then
    echo "✅ HTTP 200 OK received (fallback to full file)"
else
    echo "❌ Unexpected response:"
    echo "$RESPONSE" | head -1
fi

echo ""

# Test 7: Video Player Simulation
echo "Test 7: Video Player Seek Simulation"
echo "------------------------------------"
echo "Simulating video player seeking to 50% of video..."

HALF_POINT=$((FILE_SIZE / 2))
RESPONSE=$(curl -s -i -H "Range: bytes=$HALF_POINT-" "$BASE_URL/public/videos/test_range.mp4" | head -20)
if echo "$RESPONSE" | grep -q "206 Partial Content"; then
    echo "✅ Seek to 50% successful"
    echo "$RESPONSE" | grep "Content-Range"
else
    echo "❌ Seek failed"
fi

echo ""
echo "=================================="
echo "🎉 Range Request Testing Complete!"
echo ""

# 실제 브라우저 테스트를 위한 HTML 생성
cat > test_video_player.html << 'EOF'
<!DOCTYPE html>
<html>
<head>
    <title>Video Range Test</title>
</head>
<body>
    <h1>OTT Streaming Server - Range Request Test</h1>
    <video id="videoPlayer" width="640" height="480" controls>
        <source src="http://localhost:8080/public/videos/test_range.mp4" type="video/mp4">
        Your browser does not support the video tag.
    </video>

    <div>
        <h3>Seek Test Buttons:</h3>
        <button onclick="seekTo(0)">Start (0%)</button>
        <button onclick="seekTo(25)">25%</button>
        <button onclick="seekTo(50)">50%</button>
        <button onclick="seekTo(75)">75%</button>
        <button onclick="seekTo(100)">End (100%)</button>
    </div>

    <div id="status"></div>

    <script>
        const video = document.getElementById('videoPlayer');
        const status = document.getElementById('status');

        video.addEventListener('loadedmetadata', () => {
            status.innerHTML += `<p>✅ Video loaded - Duration: ${video.duration}s</p>`;
        });

        video.addEventListener('seeking', () => {
            status.innerHTML += `<p>⏳ Seeking to ${video.currentTime}s...</p>`;
        });

        video.addEventListener('seeked', () => {
            status.innerHTML += `<p>✅ Seeked to ${video.currentTime}s</p>`;
        });

        function seekTo(percent) {
            const targetTime = (video.duration * percent) / 100;
            video.currentTime = targetTime;
        }
    </script>
</body>
</html>
EOF

echo "📝 Test HTML page created: test_video_player.html"
echo "   Open this file in a browser to test video seeking"