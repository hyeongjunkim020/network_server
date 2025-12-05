#!/bin/bash
# Chrome QUIC 테스트 모드 실행 스크립트
# macOS / Windows (Git Bash) 크로스 플랫폼 지원

set -e

SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"

# Docker 환경 포트 설정
QUIC_ORIGIN="localhost:4001"
FRONTEND_URL="http://localhost:4000"

# OS 감지
detect_os() {
    case "$(uname -s)" in
        Darwin*)  echo "mac" ;;
        MINGW*|MSYS*|CYGWIN*) echo "windows" ;;
        Linux*)   echo "linux" ;;
        *)        echo "unknown" ;;
    esac
}

OS_TYPE=$(detect_os)
echo "감지된 OS: $OS_TYPE"

# Chrome 경로 설정
find_chrome() {
    case "$OS_TYPE" in
        mac)
            echo "/Applications/Google Chrome.app/Contents/MacOS/Google Chrome"
            ;;
        windows)
            # Windows 경로들 탐색
            local paths=(
                "/c/Program Files/Google/Chrome/Application/chrome.exe"
                "/c/Program Files (x86)/Google/Chrome/Application/chrome.exe"
                "$LOCALAPPDATA/Google/Chrome/Application/chrome.exe"
            )
            for p in "${paths[@]}"; do
                if [ -f "$p" ]; then
                    echo "$p"
                    return
                fi
            done
            # LOCALAPPDATA 변환 시도
            if [ -n "$LOCALAPPDATA" ]; then
                local win_path=$(cygpath -u "$LOCALAPPDATA/Google/Chrome/Application/chrome.exe" 2>/dev/null || echo "")
                if [ -f "$win_path" ]; then
                    echo "$win_path"
                    return
                fi
            fi
            echo ""
            ;;
        linux)
            which google-chrome || which chromium-browser || echo ""
            ;;
    esac
}

# 프로필 디렉토리 설정
get_profile_dir() {
    case "$OS_TYPE" in
        mac|linux)
            echo "/tmp/chrome-quic-profile"
            ;;
        windows)
            echo "$TEMP/chrome-quic-profile"
            ;;
    esac
}

# 인증서 경로
CERT_PATH="$SCRIPT_DIR/../certs/quic/local/server.crt"
CHROME_APP=$(find_chrome)
PROFILE_DIR=$(get_profile_dir)

# Chrome 확인
if [ -z "$CHROME_APP" ] || [ ! -f "$CHROME_APP" ]; then
    echo "[오류] Chrome을 찾을 수 없습니다."
    echo ""
    case "$OS_TYPE" in
        mac)
            echo "Chrome이 /Applications에 설치되어 있는지 확인하세요."
            ;;
        windows)
            echo "다음 경로 중 하나에 Chrome이 설치되어 있어야 합니다:"
            echo "  - C:\\Program Files\\Google\\Chrome\\Application\\chrome.exe"
            echo "  - C:\\Program Files (x86)\\Google\\Chrome\\Application\\chrome.exe"
            echo "  - %LOCALAPPDATA%\\Google\\Chrome\\Application\\chrome.exe"
            ;;
    esac
    exit 1
fi

# 인증서 파일 존재 확인
if [ ! -f "$CERT_PATH" ]; then
    echo "[오류] 인증서 파일을 찾을 수 없습니다: $CERT_PATH"
    echo ""
    echo "mkcert를 사용하여 인증서를 생성하세요:"
    echo "  cd certs/quic/local && mkcert -key-file server.key -cert-file server.crt localhost 127.0.0.1 ::1"
    exit 1
fi

# OpenSSL 찾기 (Windows Git Bash 지원)
find_openssl() {
    if command -v openssl &>/dev/null; then
        echo "openssl"
        return
    fi
    # Git for Windows OpenSSL
    local git_openssl="/c/Program Files/Git/usr/bin/openssl.exe"
    if [ -f "$git_openssl" ]; then
        echo "$git_openssl"
        return
    fi
    echo ""
}

OPENSSL_CMD=$(find_openssl)
if [ -z "$OPENSSL_CMD" ]; then
    echo "[오류] OpenSSL을 찾을 수 없습니다."
    echo ""
    echo "Git for Windows를 설치하거나 OpenSSL을 PATH에 추가하세요."
    exit 1
fi

# SPKI 해시 동적 계산
SPKI_HASH=$("$OPENSSL_CMD" x509 -pubkey -noout -in "$CERT_PATH" | \
  "$OPENSSL_CMD" pkey -pubin -outform der | \
  "$OPENSSL_CMD" dgst -sha256 -binary | \
  "$OPENSSL_CMD" base64)

echo ""
echo "=== Chrome QUIC 테스트 모드 ==="
echo "SPKI Hash: $SPKI_HASH"
echo "QUIC Origin: $QUIC_ORIGIN"
echo "Frontend: $FRONTEND_URL"
echo "인증서: $CERT_PATH"
echo ""
echo "테스트 방법:"
echo "  1. 영상 재생 시작"
echo "  2. DevTools > Network 탭 열기 (F12)"
echo "  3. Protocol 열에서 'h3' 확인"
echo ""

# Chrome 종료 핸들러
CHROME_PID=""
cleanup() {
    echo ""
    echo "Chrome을 종료합니다..."

    # 프로세스 그룹 전체 종료 (자식 프로세스 포함)
    if [ -n "$CHROME_PID" ]; then
        # macOS/Linux: 프로세스 그룹 킬
        pkill -P "$CHROME_PID" 2>/dev/null
        kill "$CHROME_PID" 2>/dev/null

        # 프로필 디렉토리로 실행된 모든 Chrome 프로세스 종료
        pkill -f "$PROFILE_DIR" 2>/dev/null

        wait "$CHROME_PID" 2>/dev/null
    fi

    echo "종료 완료."
    exit 0
}

trap cleanup SIGINT SIGTERM EXIT

# Chrome 실행
"$CHROME_APP" \
    --user-data-dir="$PROFILE_DIR" \
    --no-proxy-server \
    --enable-quic \
    --quic-version=h3 \
    --origin-to-force-quic-on="$QUIC_ORIGIN" \
    --ignore-certificate-errors-spki-list="$SPKI_HASH" \
    "$FRONTEND_URL" &

CHROME_PID=$!

echo "Chrome이 QUIC 테스트 모드로 실행되었습니다."
echo "종료하려면 Ctrl+C를 누르세요."

wait $CHROME_PID
