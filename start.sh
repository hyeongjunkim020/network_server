#!/bin/bash

# OTT Streaming Server - Full Stack Startup Script
# 백엔드와 프론트엔드를 함께 실행

echo "🚀 Starting OTT Streaming Server Full Stack"
echo "==========================================="

# Colors
GREEN='\033[0;32m'
YELLOW='\033[1;33m'
RED='\033[0;31m'
NC='\033[0m'

# Check if backend is built
if [ ! -f "backend/build/dev-unix/ott_server" ]; then
    echo -e "${YELLOW}⚠️ Backend not built. Building now...${NC}"
    cd backend
    ./build.sh
    cd ..
fi
BACKEND_EXEC="build/dev-unix/ott_server"

# Function to cleanup on exit
cleanup() {
    echo ""
    echo -e "${YELLOW}Shutting down services...${NC}"

    # Kill backend if running
    if [ ! -z "$BACKEND_PID" ]; then
        kill $BACKEND_PID 2>/dev/null
    fi

    # Kill frontend if running
    if [ ! -z "$FRONTEND_PID" ]; then
        kill $FRONTEND_PID 2>/dev/null
    fi

    # Kill any remaining processes on ports
    lsof -ti:8080 | xargs kill -9 2>/dev/null
    lsof -ti:5173 | xargs kill -9 2>/dev/null

    echo -e "${GREEN}✅ Services stopped${NC}"
    exit 0
}

# Set trap for cleanup
trap cleanup EXIT INT TERM

# Start Backend
echo -e "${GREEN}🖥️ Starting Backend Server (Port 8080)...${NC}"
cd backend
./$BACKEND_EXEC &
BACKEND_PID=$!
cd ..
sleep 2

# Check if backend started successfully
if ! lsof -ti:8080 > /dev/null; then
    echo -e "${RED}❌ Backend failed to start${NC}"
    exit 1
fi

echo -e "${GREEN}✅ Backend running on http://localhost:8080${NC}"

# Start Frontend
echo -e "${GREEN}🎨 Starting Frontend (Port 5173)...${NC}"
cd frontend

# Check if node_modules exists
if [ ! -d "node_modules" ]; then
    echo -e "${YELLOW}📦 Installing frontend dependencies...${NC}"
    npm install
fi

npm run dev &
FRONTEND_PID=$!
cd ..

# Wait for frontend to start
sleep 5

echo ""
echo "==========================================="
echo -e "${GREEN}✅ OTT Streaming Server is running!${NC}"
echo "==========================================="
echo ""
echo "📍 Access points:"
echo "   Frontend: http://localhost:5173"
echo "   Backend API: http://localhost:8080/api"
echo ""
echo "📊 Default admin credentials:"
echo "   Username: admin"
echo "   Password: admin123"
echo ""
echo "Press Ctrl+C to stop all services"
echo ""

# Keep script running
wait