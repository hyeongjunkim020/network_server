#!/bin/bash

# 부하 테스트 스크립트 - DB 연결 풀 성능 검증
# 병렬 읽기 작업으로 성능 향상 측정

SERVER_URL="http://localhost:8080"
CONCURRENT_USERS=20
REQUESTS_PER_USER=50
TEST_DURATION=30

echo "========================================"
echo "🔥 OTT 서버 부하 테스트"
echo "========================================"
echo "대상: $SERVER_URL"
echo "동시 사용자: $CONCURRENT_USERS"
echo "사용자당 요청: $REQUESTS_PER_USER"
echo ""

# 로그인하여 토큰 획득
echo "🔐 인증 토큰 획득 중..."
LOGIN_RESPONSE=$(curl -s -X POST -H "Content-Type: application/json" \
    -d '{"username":"admin","password":"admin123"}' \
    "$SERVER_URL/api/login")

TOKEN=$(echo $LOGIN_RESPONSE | grep -o '"token":"[^"]*' | cut -d'"' -f4)

if [ -z "$TOKEN" ]; then
    echo "❌ 로그인 실패!"
    exit 1
fi

echo "✅ 토큰 획득 성공"
echo ""

# 결과 파일 초기화
RESULT_FILE="/tmp/load_test_results_$$.txt"
> $RESULT_FILE

# 워커 함수 - 각 동시 사용자 시뮬레이션
run_worker() {
    local worker_id=$1
    local start_time=$(date +%s%N)

    for i in $(seq 1 $REQUESTS_PER_USER); do
        # 비디오 목록 조회 (읽기 작업)
        response_time=$(curl -s -o /dev/null -w "%{time_total}" \
            -H "Authorization: Bearer $TOKEN" \
            "$SERVER_URL/api/videos")

        echo "$worker_id,$i,$response_time" >> $RESULT_FILE

        # 랜덤한 비디오 정보 조회
        video_id=$((RANDOM % 3 + 1))
        curl -s -o /dev/null \
            -H "Authorization: Bearer $TOKEN" \
            "$SERVER_URL/api/video/$video_id"
    done

    local end_time=$(date +%s%N)
    local duration=$(( ($end_time - $start_time) / 1000000 ))
    echo "Worker $worker_id 완료: ${duration}ms"
}

echo "🚀 부하 테스트 시작..."
echo "동시에 $CONCURRENT_USERS 명의 사용자가 요청을 보냅니다..."
echo ""

# 백그라운드로 모든 워커 실행
start_time=$(date +%s)

for worker_id in $(seq 1 $CONCURRENT_USERS); do
    run_worker $worker_id &
done

# 모든 워커 완료 대기
wait

end_time=$(date +%s)
total_duration=$(($end_time - $start_time))

echo ""
echo "========================================"
echo "📊 테스트 결과 분석"
echo "========================================"

# 통계 계산
total_requests=$(wc -l < $RESULT_FILE)
avg_response=$(awk -F',' '{sum+=$3; count++} END {printf "%.3f", sum/count}' $RESULT_FILE)
min_response=$(awk -F',' 'NR==1{min=$3} {if($3<min) min=$3} END {printf "%.3f", min}' $RESULT_FILE)
max_response=$(awk -F',' 'NR==1{max=$3} {if($3>max) max=$3} END {printf "%.3f", max}' $RESULT_FILE)
requests_per_second=$(echo "scale=2; $total_requests / $total_duration" | bc)

echo "총 실행 시간: ${total_duration}초"
echo "총 요청 수: $total_requests"
echo "초당 요청 처리량: $requests_per_second req/s"
echo ""
echo "응답 시간 통계:"
echo "  - 평균: ${avg_response}초"
echo "  - 최소: ${min_response}초"
echo "  - 최대: ${max_response}초"
echo ""

# 백분위수 계산
p50=$(awk -F',' '{print $3}' $RESULT_FILE | sort -n | awk 'NR==int(NR*0.5) {printf "%.3f", $1}')
p90=$(awk -F',' '{print $3}' $RESULT_FILE | sort -n | awk 'NR==int(NR*0.9) {printf "%.3f", $1}')
p99=$(awk -F',' '{print $3}' $RESULT_FILE | sort -n | awk 'NR==int(NR*0.99) {printf "%.3f", $1}')

echo "응답 시간 백분위수:"
echo "  - P50: ${p50}초"
echo "  - P90: ${p90}초"
echo "  - P99: ${p99}초"
echo ""

# 성능 평가
echo "========================================"
echo "🎯 성능 평가"
echo "========================================"

if (( $(echo "$requests_per_second > 100" | bc -l) )); then
    echo "✅ 우수: 초당 100+ 요청 처리"
elif (( $(echo "$requests_per_second > 50" | bc -l) )); then
    echo "👍 양호: 초당 50-100 요청 처리"
else
    echo "⚠️  개선 필요: 초당 50 미만 요청 처리"
fi

if (( $(echo "$avg_response < 0.1" | bc -l) )); then
    echo "✅ 응답 시간 우수: 평균 100ms 미만"
elif (( $(echo "$avg_response < 0.5" | bc -l) )); then
    echo "👍 응답 시간 양호: 평균 500ms 미만"
else
    echo "⚠️  응답 시간 개선 필요: 평균 500ms 이상"
fi

echo ""
echo "💡 DB 연결 풀 효과:"
echo "  - WAL 모드로 동시 읽기 성능 향상"
echo "  - 5개 연결로 병렬 쿼리 처리"
echo "  - 연결 재사용으로 오버헤드 감소"

# 정리
rm -f $RESULT_FILE

echo ""
echo "✅ 부하 테스트 완료!"