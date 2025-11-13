#!/bin/bash

# 관리자 API 테스트 스크립트
# 색상 코드
GREEN='\033[0;32m'
RED='\033[0;31m'
YELLOW='\033[1;33m'
BLUE='\033[0;34m'
NC='\033[0m' # No Color

API_URL="http://localhost:8080"
ADMIN_TOKEN=""
USER_TOKEN=""
TEST_USER_ID=""

echo -e "${BLUE}========================================${NC}"
echo -e "${BLUE}     관리자 API 테스트 시작${NC}"
echo -e "${BLUE}========================================${NC}"

# 1. 관리자 로그인
echo -e "\n${YELLOW}1. 관리자 로그인 테스트${NC}"
ADMIN_RESPONSE=$(curl -s -X POST "$API_URL/api/login" \
  -H "Content-Type: application/json" \
  -d '{"username": "admin", "password": "admin123"}')

if echo "$ADMIN_RESPONSE" | grep -q "token"; then
  ADMIN_TOKEN=$(echo "$ADMIN_RESPONSE" | grep -o '"token":"[^"]*' | sed 's/"token":"//')
  echo -e "${GREEN}✓ 관리자 로그인 성공${NC}"
  echo -e "  토큰: ${ADMIN_TOKEN:0:20}..."
else
  echo -e "${RED}✗ 관리자 로그인 실패${NC}"
  echo "$ADMIN_RESPONSE"
  exit 1
fi

# 2. 모든 사용자 조회
echo -e "\n${YELLOW}2. 모든 사용자 조회 테스트${NC}"
USERS_RESPONSE=$(curl -s -X GET "$API_URL/api/admin/users" \
  -H "Authorization: Bearer $ADMIN_TOKEN")

if echo "$USERS_RESPONSE" | grep -q "users"; then
  echo -e "${GREEN}✓ 사용자 목록 조회 성공${NC}"
  echo "$USERS_RESPONSE" | python3 -m json.tool | head -20
else
  echo -e "${RED}✗ 사용자 목록 조회 실패${NC}"
  echo "$USERS_RESPONSE"
fi

# 3. 새 사용자 추가
echo -e "\n${YELLOW}3. 새 사용자 추가 테스트${NC}"
TIMESTAMP=$(date +%s)
NEW_USER="testuser_$TIMESTAMP"
ADD_USER_RESPONSE=$(curl -s -X POST "$API_URL/api/admin/users" \
  -H "Authorization: Bearer $ADMIN_TOKEN" \
  -H "Content-Type: application/json" \
  -d "{\"username\": \"$NEW_USER\", \"password\": \"demo-pass\", \"email\": \"$NEW_USER@test.com\", \"is_admin\": \"false\"}")

if echo "$ADD_USER_RESPONSE" | grep -q "success"; then
  echo -e "${GREEN}✓ 사용자 추가 성공${NC}"
  TEST_USER_ID=$(echo "$ADD_USER_RESPONSE" | grep -o '"user_id":[0-9]*' | sed 's/"user_id"://')
  echo -e "  새 사용자: $NEW_USER (ID: $TEST_USER_ID)"
else
  echo -e "${RED}✗ 사용자 추가 실패${NC}"
  echo "$ADD_USER_RESPONSE"
fi

# 4. 사용자를 관리자로 변경
if [ ! -z "$TEST_USER_ID" ]; then
  echo -e "\n${YELLOW}4. 사용자 관리자 권한 부여 테스트${NC}"
  ADMIN_STATUS_RESPONSE=$(curl -s -X PUT "$API_URL/api/admin/users/$TEST_USER_ID/admin" \
    -H "Authorization: Bearer $ADMIN_TOKEN" \
    -H "Content-Type: application/json" \
    -d '{"is_admin": "true"}')

  if echo "$ADMIN_STATUS_RESPONSE" | grep -q "success"; then
    echo -e "${GREEN}✓ 관리자 권한 부여 성공${NC}"
  else
    echo -e "${RED}✗ 관리자 권한 부여 실패${NC}"
    echo "$ADMIN_STATUS_RESPONSE"
  fi
fi

# 5. 비밀번호 재설정
if [ ! -z "$TEST_USER_ID" ]; then
  echo -e "\n${YELLOW}5. 비밀번호 재설정 테스트${NC}"
  PASSWORD_RESET_RESPONSE=$(curl -s -X PUT "$API_URL/api/admin/users/$TEST_USER_ID/password" \
    -H "Authorization: Bearer $ADMIN_TOKEN" \
    -H "Content-Type: application/json" \
    -d '{"password": "newpass123"}')

  if echo "$PASSWORD_RESET_RESPONSE" | grep -q "success"; then
    echo -e "${GREEN}✓ 비밀번호 재설정 성공${NC}"
  else
    echo -e "${RED}✗ 비밀번호 재설정 실패${NC}"
    echo "$PASSWORD_RESET_RESPONSE"
  fi
fi

# 6. 모든 영상 조회
echo -e "\n${YELLOW}6. 모든 영상 조회 테스트${NC}"
VIDEOS_RESPONSE=$(curl -s -X GET "$API_URL/api/admin/videos" \
  -H "Authorization: Bearer $ADMIN_TOKEN")

if echo "$VIDEOS_RESPONSE" | grep -q "videos"; then
  echo -e "${GREEN}✓ 영상 목록 조회 성공${NC}"
  echo "$VIDEOS_RESPONSE" | python3 -m json.tool | head -20
else
  echo -e "${RED}✗ 영상 목록 조회 실패${NC}"
  echo "$VIDEOS_RESPONSE"
fi

# 7. 영상 폴더 스캔
echo -e "\n${YELLOW}7. 영상 폴더 스캔 테스트${NC}"
SCAN_RESPONSE=$(curl -s -X POST "$API_URL/api/admin/videos/scan" \
  -H "Authorization: Bearer $ADMIN_TOKEN")

if echo "$SCAN_RESPONSE" | grep -q "success"; then
  echo -e "${GREEN}✓ 영상 폴더 스캔 성공${NC}"
  echo "$SCAN_RESPONSE"
else
  echo -e "${RED}✗ 영상 폴더 스캔 실패${NC}"
  echo "$SCAN_RESPONSE"
fi

# 8. 시스템 통계 조회
echo -e "\n${YELLOW}8. 시스템 통계 조회 테스트${NC}"
STATS_RESPONSE=$(curl -s -X GET "$API_URL/api/admin/stats" \
  -H "Authorization: Bearer $ADMIN_TOKEN")

if echo "$STATS_RESPONSE" | grep -q "stats"; then
  echo -e "${GREEN}✓ 시스템 통계 조회 성공${NC}"
  echo "$STATS_RESPONSE" | python3 -m json.tool
else
  echo -e "${RED}✗ 시스템 통계 조회 실패${NC}"
  echo "$STATS_RESPONSE"
fi

# 9. 일반 사용자로 관리자 API 접근 시도 (권한 확인)
echo -e "\n${YELLOW}9. 권한 확인 테스트${NC}"
echo -e "  일반 사용자로 로그인..."

if [ ! -z "$NEW_USER" ]; then
  USER_LOGIN_RESPONSE=$(curl -s -X POST "$API_URL/api/login" \
    -H "Content-Type: application/json" \
    -d "{\"username\": \"$NEW_USER\", \"password\": \"newpass123\"}")

  if echo "$USER_LOGIN_RESPONSE" | grep -q "token"; then
    USER_TOKEN=$(echo "$USER_LOGIN_RESPONSE" | grep -o '"token":"[^"]*' | sed 's/"token":"//')

    # 관리자 권한 제거 (다시 일반 사용자로)
    curl -s -X PUT "$API_URL/api/admin/users/$TEST_USER_ID/admin" \
      -H "Authorization: Bearer $ADMIN_TOKEN" \
      -H "Content-Type: application/json" \
      -d '{"is_admin": "false"}' > /dev/null

    # 일반 사용자로 관리자 API 접근 시도
    FORBIDDEN_RESPONSE=$(curl -s -X GET "$API_URL/api/admin/users" \
      -H "Authorization: Bearer $USER_TOKEN")

    if echo "$FORBIDDEN_RESPONSE" | grep -q "Forbidden\|권한\|admin"; then
      echo -e "${GREEN}✓ 권한 확인 성공 (일반 사용자 접근 차단)${NC}"
    else
      echo -e "${RED}✗ 권한 확인 실패 (일반 사용자가 접근 가능!)${NC}"
      echo "$FORBIDDEN_RESPONSE"
    fi
  fi
fi

# 10. 테스트 사용자 삭제
if [ ! -z "$TEST_USER_ID" ]; then
  echo -e "\n${YELLOW}10. 사용자 삭제 테스트${NC}"
  DELETE_RESPONSE=$(curl -s -X DELETE "$API_URL/api/admin/users/$TEST_USER_ID" \
    -H "Authorization: Bearer $ADMIN_TOKEN")

  if echo "$DELETE_RESPONSE" | grep -q "success"; then
    echo -e "${GREEN}✓ 사용자 삭제 성공${NC}"
  else
    echo -e "${RED}✗ 사용자 삭제 실패${NC}"
    echo "$DELETE_RESPONSE"
  fi
fi

# 11. 자기 자신 삭제 시도 (실패해야 함)
echo -e "\n${YELLOW}11. 자기 자신 삭제 방지 테스트${NC}"
SELF_DELETE_RESPONSE=$(curl -s -X DELETE "$API_URL/api/admin/users/1" \
  -H "Authorization: Bearer $ADMIN_TOKEN")

if echo "$SELF_DELETE_RESPONSE" | grep -q "Cannot delete yourself"; then
  echo -e "${GREEN}✓ 자기 자신 삭제 방지 성공${NC}"
else
  echo -e "${RED}✗ 자기 자신 삭제 방지 실패${NC}"
  echo "$SELF_DELETE_RESPONSE"
fi

echo -e "\n${BLUE}========================================${NC}"
echo -e "${BLUE}     관리자 API 테스트 완료${NC}"
echo -e "${BLUE}========================================${NC}"

echo -e "\n${GREEN}프론트엔드 관리자 페이지 접근 가능:${NC}"
echo -e "  ${BLUE}http://localhost:5173${NC} → 로그인 (admin/admin123)"
echo -e "  로그인 후 '🛠️ 관리' 버튼 클릭"
echo -e "  - 관리자 대시보드: ${BLUE}http://localhost:5173/admin${NC}"
echo -e "  - 사용자 관리: ${BLUE}http://localhost:5173/admin/users${NC}"
echo -e "  - 영상 관리: ${BLUE}http://localhost:5173/admin/videos${NC}"