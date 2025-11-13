#!/bin/bash

# Simple JWT Test - Create unique user for each test

echo "🔐 Simple JWT Authentication Test"
echo "=================================="

# Generate unique username
TIMESTAMP=$(date +%s)
USERNAME="testuser_$TIMESTAMP"
PASSWORD="Test123!"
EMAIL="test_${TIMESTAMP}@example.com"

echo "Creating test user: $USERNAME"

# Start server
./build/ott_server &
SERVER_PID=$!
sleep 2

# Register
echo ""
echo "1️⃣ Registering new user..."
curl -s -X POST "http://localhost:8080/api/register" \
  -H "Content-Type: application/json" \
  -d "{\"username\":\"$USERNAME\",\"password\":\"$PASSWORD\",\"email\":\"$EMAIL\"}" | jq .

# Login
echo ""
echo "2️⃣ Logging in..."
RESPONSE=$(curl -s -X POST "http://localhost:8080/api/login" \
  -H "Content-Type: application/json" \
  -d "{\"username\":\"$USERNAME\",\"password\":\"$PASSWORD\"}")

echo "Response:"
echo "$RESPONSE" | jq .

# Extract token
TOKEN=$(echo "$RESPONSE" | jq -r .token 2>/dev/null)

if [ "$TOKEN" != "null" ] && [ -n "$TOKEN" ]; then
    echo ""
    echo "✅ JWT Token received!"
    echo ""
    echo "Token structure:"
    IFS='.' read -ra PARTS <<< "$TOKEN"
    echo "  Header: $(echo ${PARTS[0]} | base64 -d 2>/dev/null | jq . 2>/dev/null || echo 'Invalid')"
    echo "  Payload: $(echo ${PARTS[1]} | base64 -d 2>/dev/null | jq . 2>/dev/null || echo 'Invalid')"
    echo "  Signature: ${PARTS[2]:0:20}..."
else
    echo ""
    echo "❌ No token received"
fi

# Cleanup
kill $SERVER_PID 2>/dev/null
echo ""
echo "Test complete"