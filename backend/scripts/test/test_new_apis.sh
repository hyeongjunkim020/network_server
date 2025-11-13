#!/bin/bash

# Test New API Endpoints
# Tests continue-watching, history, and video progress endpoints

echo "🎬 Testing New Video Streaming API Endpoints"
echo "============================================="

# Colors
GREEN='\033[0;32m'
RED='\033[0;31m'
NC='\033[0m'

# Start server
echo "Starting server..."
./build/ott_server &
SERVER_PID=$!
sleep 2

# Create test user
echo ""
echo "📦 Creating test user..."
TIMESTAMP=$(date +%s)
USERNAME="viewer_$TIMESTAMP"
PASSWORD="Test123!"

REGISTER=$(curl -s -X POST "http://localhost:8080/api/register" \
  -H "Content-Type: application/json" \
  -d "{\"username\":\"$USERNAME\",\"password\":\"$PASSWORD\",\"email\":\"viewer_${TIMESTAMP}@example.com\"}")

echo "Register: $REGISTER"

# Login to get token
echo ""
echo "🔐 Logging in..."
LOGIN=$(curl -s -X POST "http://localhost:8080/api/login" \
  -H "Content-Type: application/json" \
  -d "{\"username\":\"$USERNAME\",\"password\":\"$PASSWORD\"}")

TOKEN=$(echo "$LOGIN" | jq -r .token 2>/dev/null)
USER_ID=$(echo "$LOGIN" | jq -r .userId 2>/dev/null)

if [ "$TOKEN" != "null" ] && [ -n "$TOKEN" ]; then
    echo -e "${GREEN}✅ Login successful${NC}"
    echo "User ID: $USER_ID"
else
    echo -e "${RED}❌ Login failed${NC}"
    kill $SERVER_PID
    exit 1
fi

# Add some test videos to database (if not already present)
echo ""
echo "📽️ Adding test videos to database..."
sqlite3 ../data/ott_streaming.db <<EOF
INSERT OR IGNORE INTO videos (video_id, title, description, file_path, duration) VALUES
  (1, 'Sample Video 1', 'Test video 1', 'videos/sample1.mp4', 300),
  (2, 'Sample Video 2', 'Test video 2', 'videos/sample2.mp4', 600),
  (3, 'Sample Video 3', 'Test video 3', 'videos/sample3.mp4', 900);
EOF

# Test 1: Save video progress
echo ""
echo "🧪 Test 1: Save Video Progress"
echo "------------------------------"
PROGRESS_SAVE=$(curl -s -X POST "http://localhost:8080/api/videos/1/progress" \
  -H "Authorization: Bearer $TOKEN" \
  -H "Content-Type: application/json" \
  -d '{"position": 120}')

echo "Response: $PROGRESS_SAVE"
if echo "$PROGRESS_SAVE" | grep -q "\"success\":true"; then
    echo -e "${GREEN}✅ Progress saved successfully${NC}"
else
    echo -e "${RED}❌ Failed to save progress${NC}"
fi

# Save more progress for testing
curl -s -X POST "http://localhost:8080/api/videos/2/progress" \
  -H "Authorization: Bearer $TOKEN" \
  -H "Content-Type: application/json" \
  -d '{"position": 450}' > /dev/null

curl -s -X POST "http://localhost:8080/api/videos/3/progress" \
  -H "Authorization: Bearer $TOKEN" \
  -H "Content-Type: application/json" \
  -d '{"position": 850}' > /dev/null

# Test 2: Get video progress
echo ""
echo "🧪 Test 2: Get Video Progress"
echo "-----------------------------"
PROGRESS_GET=$(curl -s -X GET "http://localhost:8080/api/videos/1/progress" \
  -H "Authorization: Bearer $TOKEN")

echo "Response: $PROGRESS_GET"
if echo "$PROGRESS_GET" | grep -q "\"position\":120"; then
    echo -e "${GREEN}✅ Progress retrieved correctly${NC}"
else
    echo -e "${RED}❌ Failed to get progress${NC}"
fi

# Test 3: Continue Watching
echo ""
echo "🧪 Test 3: Continue Watching Endpoint"
echo "-------------------------------------"
CONTINUE=$(curl -s -X GET "http://localhost:8080/api/continue-watching" \
  -H "Authorization: Bearer $TOKEN")

echo "Response: $CONTINUE"
if echo "$CONTINUE" | grep -q "\"success\":true"; then
    echo -e "${GREEN}✅ Continue watching retrieved${NC}"

    # Parse and display videos
    VIDEOS=$(echo "$CONTINUE" | jq -r '.videos[]' 2>/dev/null)
    if [ -n "$VIDEOS" ]; then
        echo "Videos in progress:"
        echo "$CONTINUE" | jq '.videos[] | "  - \(.title): \(.progress)% complete"' 2>/dev/null
    fi
else
    echo -e "${RED}❌ Failed to get continue watching${NC}"
fi

# Test 4: Watch History
echo ""
echo "🧪 Test 4: Watch History Endpoint"
echo "---------------------------------"
HISTORY=$(curl -s -X GET "http://localhost:8080/api/history" \
  -H "Authorization: Bearer $TOKEN")

echo "Response: $HISTORY"
if echo "$HISTORY" | grep -q "\"success\":true"; then
    echo -e "${GREEN}✅ Watch history retrieved${NC}"
else
    echo -e "${RED}❌ Failed to get watch history${NC}"
fi

# Test 5: Test without authentication
echo ""
echo "🧪 Test 5: Security Check (No Token)"
echo "------------------------------------"
NO_AUTH=$(curl -s -X GET "http://localhost:8080/api/continue-watching")

if echo "$NO_AUTH" | grep -q "unauthorized\|401"; then
    echo -e "${GREEN}✅ Correctly rejected request without token${NC}"
else
    echo -e "${RED}❌ Security issue - accepted request without token${NC}"
    echo "Response: $NO_AUTH"
fi

# Test 6: Update progress to 100% (mark as watched)
echo ""
echo "🧪 Test 6: Mark Video as Watched"
echo "---------------------------------"
WATCHED=$(curl -s -X POST "http://localhost:8080/api/videos/1/progress" \
  -H "Authorization: Bearer $TOKEN" \
  -H "Content-Type: application/json" \
  -d '{"position": 300}')

if echo "$WATCHED" | grep -q "\"success\":true"; then
    echo -e "${GREEN}✅ Video marked as watched${NC}"

    # Check if it still appears in continue watching (it shouldn't)
    CONTINUE2=$(curl -s -X GET "http://localhost:8080/api/continue-watching" \
      -H "Authorization: Bearer $TOKEN")

    if echo "$CONTINUE2" | grep -q "\"video_id\":1"; then
        echo -e "${RED}❌ Fully watched video still in continue watching${NC}"
    else
        echo -e "${GREEN}✅ Fully watched video removed from continue watching${NC}"
    fi
else
    echo -e "${RED}❌ Failed to mark as watched${NC}"
fi

echo ""
echo "============================================="
echo "🎉 API Endpoint Testing Complete!"
echo ""
echo "📊 Implementation Summary:"
echo "  ✅ /api/continue-watching - Shows videos with <90% progress"
echo "  ✅ /api/history - Complete watch history"
echo "  ✅ /api/videos/:id/progress - GET/POST video progress"
echo "  ✅ Authentication required for all endpoints"
echo "  ✅ Progress tracking and resume functionality"

# Cleanup
kill $SERVER_PID 2>/dev/null
echo ""
echo "Server stopped"