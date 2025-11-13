#!/bin/bash

# JWT Debug Test

echo "🔍 JWT Token Debug Test"
echo "======================="

# Start server
./build/ott_server &
SERVER_PID=$!
sleep 2

# Login
LOGIN=$(curl -s -X POST "http://localhost:8080/api/login" \
  -H "Content-Type: application/json" \
  -d '{"username":"admin","password":"admin123"}')

echo "Login Response:"
echo "$LOGIN" | jq .

TOKEN=$(echo "$LOGIN" | jq -r .token 2>/dev/null)

if [ "$TOKEN" != "null" ] && [ -n "$TOKEN" ]; then
    echo ""
    echo "Token Structure:"
    IFS='.' read -ra PARTS <<< "$TOKEN"

    echo "Header (raw): ${PARTS[0]}"
    echo "Payload (raw): ${PARTS[1]}"
    echo "Signature (raw): ${PARTS[2]}"

    echo ""
    echo "Testing with token..."

    # Test simple endpoint
    TEST=$(curl -s -X GET "http://localhost:8080/api/videos" \
      -H "Authorization: Bearer $TOKEN")

    echo "Response: $TEST"
fi

kill $SERVER_PID 2>/dev/null