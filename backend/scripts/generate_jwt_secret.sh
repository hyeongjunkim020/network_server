#!/bin/bash
# JWT_SECRET 자동 생성 스크립트
# 64자 이상의 암호학적으로 안전한 무작위 문자열을 생성합니다.

ENV_FILE="${1:-.env}"
MIN_LENGTH=64

# 색상 정의
RED='\033[0;31m'
GREEN='\033[0;32m'
YELLOW='\033[1;33m'
NC='\033[0m' # No Color

echo "=========================================="
echo "  JWT_SECRET 자동 생성 스크립트"
echo "=========================================="

# .env 파일 존재 여부 확인
if [ ! -f "$ENV_FILE" ]; then
    echo -e "${RED}[ERROR] .env 파일을 찾을 수 없습니다: $ENV_FILE${NC}"
    exit 1
fi

# 현재 JWT_SECRET 추출
CURRENT_SECRET=$(grep "^JWT_SECRET=" "$ENV_FILE" | cut -d'=' -f2-)

if [ -z "$CURRENT_SECRET" ]; then
    echo -e "${YELLOW}[INFO] JWT_SECRET이 설정되지 않았습니다. 새로 생성합니다.${NC}"
elif [ ${#CURRENT_SECRET} -lt $MIN_LENGTH ]; then
    echo -e "${YELLOW}[WARN] 현재 JWT_SECRET이 너무 짧습니다 (${#CURRENT_SECRET}자 < ${MIN_LENGTH}자).${NC}"
    echo -e "${YELLOW}[INFO] 더 안전한 시크릿을 생성합니다.${NC}"
else
    echo -e "${GREEN}[OK] 현재 JWT_SECRET이 이미 충분히 길습니다 (${#CURRENT_SECRET}자).${NC}"
    read -p "그래도 새로운 시크릿을 생성하시겠습니까? (y/N): " CONFIRM
    if [ "$CONFIRM" != "y" ] && [ "$CONFIRM" != "Y" ]; then
        echo "취소되었습니다."
        exit 0
    fi
fi

# 새 JWT_SECRET 생성 (64자, URL-safe base64)
NEW_SECRET=$(openssl rand -base64 48 | tr -d '\n' | tr '+/' '-_' | cut -c1-64)

if [ -z "$NEW_SECRET" ] || [ ${#NEW_SECRET} -lt $MIN_LENGTH ]; then
    echo -e "${RED}[ERROR] 시크릿 생성 실패. OpenSSL이 설치되어 있는지 확인하세요.${NC}"
    exit 1
fi

echo ""
echo -e "${GREEN}[SUCCESS] 새 JWT_SECRET 생성 완료 (${#NEW_SECRET}자)${NC}"
echo "새 시크릿: ${NEW_SECRET:0:10}...${NEW_SECRET: -10} (보안상 일부만 표시)"

# 백업 생성
BACKUP_FILE="${ENV_FILE}.backup.$(date +%Y%m%d_%H%M%S)"
cp "$ENV_FILE" "$BACKUP_FILE"
echo -e "${GREEN}[INFO] 백업 생성: $BACKUP_FILE${NC}"

# .env 파일 업데이트
if grep -q "^JWT_SECRET=" "$ENV_FILE"; then
    # 기존 JWT_SECRET 라인 교체
    if [[ "$OSTYPE" == "darwin"* ]]; then
        # macOS
        sed -i '' "s|^JWT_SECRET=.*|JWT_SECRET=$NEW_SECRET|" "$ENV_FILE"
    else
        # Linux
        sed -i "s|^JWT_SECRET=.*|JWT_SECRET=$NEW_SECRET|" "$ENV_FILE"
    fi
else
    # JWT_SECRET 라인 추가
    echo "JWT_SECRET=$NEW_SECRET" >> "$ENV_FILE"
fi

echo -e "${GREEN}[SUCCESS] .env 파일이 업데이트되었습니다.${NC}"
echo ""
echo -e "${YELLOW}[IMPORTANT] 서버를 재시작하면 기존 JWT 토큰이 무효화됩니다.${NC}"
echo -e "${YELLOW}[IMPORTANT] 모든 사용자가 다시 로그인해야 합니다.${NC}"
echo ""
