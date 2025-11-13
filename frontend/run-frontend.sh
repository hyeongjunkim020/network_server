#!/bin/bash

# Frontend Development Server Runner

set -e

echo "🎨 OTT Streaming Frontend"
echo "========================="

# Check if running from frontend directory
if [ ! -f "package.json" ]; then
    echo "❌ Error: Must run from frontend directory"
    exit 1
fi

# Install dependencies
echo ""
echo "📦 Checking dependencies..."
if [ ! -d "node_modules" ]; then
    echo "Installing frontend dependencies..."
    npm install
fi

# Run
echo ""
echo "========================="
echo "✅ Starting frontend on http://localhost:5173"
echo "========================="
echo ""
npm run dev
