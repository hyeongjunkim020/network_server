
#!/bin/bash

# Simple build script for Unix/macOS
# Usage: ./build.sh [dev|release] [clean]

BUILD_TYPE="${1:-dev}"
CLEAN="${2}"

# Colors for output
GREEN='\033[0;32m'
YELLOW='\033[1;33m'
RED='\033[0;31m'
NC='\033[0m' # No Color

echo "🏗️  OTT Streaming Server Build"
echo "=============================="

# Check for CMake
if ! command -v cmake &> /dev/null; then
    echo -e "${RED}❌ CMake not found${NC}"
    echo "Please install CMake:"
    if [[ "$OSTYPE" == "darwin"* ]]; then
        echo "  brew install cmake"
    else
        echo "  sudo apt-get install cmake"
    fi
    exit 1
fi

# Clean if requested
if [ "$CLEAN" == "clean" ]; then
    echo -e "${YELLOW}🧹 Cleaning previous builds...${NC}"
    rm -rf build/
fi

# Determine preset based on OS
if [[ "$OSTYPE" == "msys" ]] || [[ "$OSTYPE" == "cygwin" ]]; then
    PRESET="${BUILD_TYPE}-windows"
else
    PRESET="${BUILD_TYPE}-unix"
fi

# Configure and build
echo -e "${YELLOW}⚙️  Configuring (${BUILD_TYPE} mode)...${NC}"
if cmake --preset ${PRESET} > /dev/null 2>&1; then
    echo -e "${GREEN}✅ Configuration successful${NC}"
else
    # Fallback for older CMake versions without preset support
    echo -e "${YELLOW}⚠️  CMake presets not supported, using fallback...${NC}"
    mkdir -p build/${BUILD_TYPE}
    cd build/${BUILD_TYPE}

    if [ "$BUILD_TYPE" == "release" ]; then
        cmake -DCMAKE_BUILD_TYPE=Release ../.. > /dev/null 2>&1
    else
        cmake -DCMAKE_BUILD_TYPE=Debug ../.. > /dev/null 2>&1
    fi
    cd ../..
fi

echo -e "${YELLOW}🔨 Building...${NC}"
if cmake --build build/${PRESET} 2> /dev/null || cmake --build build/${BUILD_TYPE} 2> /dev/null; then
    echo -e "${GREEN}✅ Build successful!${NC}"
    echo ""
    echo "📁 Executable location: build/${PRESET}/ott_server"
    echo ""
    echo "To run the server:"
    echo "  ./build/${PRESET}/ott_server"
    echo ""
    echo "Or use the run script:"
    echo "  ./run.sh"
else
    echo -e "${RED}❌ Build failed${NC}"
    echo "Run with verbose output for details:"
    echo "  cmake --build build/${BUILD_TYPE} --verbose"
    exit 1
fi