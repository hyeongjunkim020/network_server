#!/bin/bash
# Chrome QUIC 테스트 모드 실행 스크립트
# 자체 서명 인증서로 QUIC 연결 테스트용

CHROME_APP="/Applications/Google Chrome.app/Contents/MacOS/Google Chrome"
PROFILE_DIR="/tmp/chrome-quic-profile"
SPKI_HASH="3srPDsV2DRYro2PZS64r2hYCvl5IGbVIixmrRnr9jtA="
QUIC_ORIGIN="localhost:19443"
FRONTEND_URL="http://localhost:5173"

echo "=== Chrome QUIC 테스트 모드 ==="
echo "SPKI Hash: $SPKI_HASH"
echo "QUIC Origin: $QUIC_ORIGIN"
echo "Frontend: $FRONTEND_URL"
echo ""
echo "테스트 방법:"
echo "1. 영상 재생 시작"
echo "2. DevTools > Network 탭 열기"
echo "3. Protocol 열에서 'h3' 확인"
echo ""

"$CHROME_APP" \
    --user-data-dir="$PROFILE_DIR" \
    --no-proxy-server \
    --enable-quic \
    --quic-version=h3 \
    --origin-to-force-quic-on="$QUIC_ORIGIN" \
    --ignore-certificate-errors-spki-list="$SPKI_HASH" \
    --remote-debugging-port=9222 \
    "$FRONTEND_URL"
