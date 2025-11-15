# 이어보기 기능 구현 완료

## 개요
사용자가 이전에 보던 영상을 다시 재생할 때, 저장된 시청 위치부터 계속 볼지 또는 처음부터 볼지 선택할 수 있는 모달 다이얼로그를 추가했습니다.

## 구현 내용

### 1. 새로 생성된 파일
**frontend/src/components/ContinueWatchingModal.jsx**
- 이어보기 선택 모달 컴포넌트
- 저장된 시청 위치와 진행률 표시
- "이어보기" / "처음부터 보기" 선택 버튼
- ESC 키와 외부 클릭으로 모달 닫기 지원

### 2. 수정된 파일
**frontend/src/components/VideoPlayer.jsx**
- ContinueWatchingModal 컴포넌트 import 추가
- 모달 표시 상태 관리 (showContinueModal, userChoice)
- 시청 위치 체크 로직 수정:
  - 저장된 위치가 5초 이상이고 전체 길이의 90% 미만일 때 모달 표시
  - 사용자 선택에 따라 재생 위치 결정
- 모달 핸들러 함수 추가:
  - handleContinue(): 이어보기
  - handleStartOver(): 처음부터 보기
  - handleModalClose(): 모달 닫기 (처음부터 재생)

## 기능 동작 방식

### 1. 시청 기록이 있는 경우
1. 사용자가 영상 클릭
2. VideoPlayer 로드
3. 백엔드에서 저장된 시청 위치(savedPosition) 가져오기
4. 비디오 메타데이터 로드 완료 시:
   - savedPosition > 5초 && savedPosition < duration * 0.9 → 모달 표시
   - 그렇지 않으면 → 바로 재생

### 2. 모달 선택 옵션
- **이어보기**: 저장된 위치부터 재생 (빨간색 버튼)
- **처음부터 보기**: 0초부터 재생 (회색 버튼)
- **취소** (또는 ESC/외부 클릭): 처음부터 재생

### 3. 시청 위치 저장
- 기존 로직 유지: 15초마다 자동 저장
- 페이지 이탈 시 저장

## 백엔드 API (기존 구현 활용)

### 엔드포인트
- `GET /api/video/:id` - 비디오 정보와 저장된 시청 위치(watchPosition) 반환
- `POST /api/watch/save` - 시청 위치 저장
  ```json
  {
    "videoId": 5,
    "position": 123
  }
  ```
- `GET /api/continue-watching` - 이어보기 목록 조회 (90% 미만 시청한 영상들)

### 데이터베이스
**watch_history 테이블**
```sql
CREATE TABLE watch_history (
    history_id INTEGER PRIMARY KEY,
    user_id INTEGER NOT NULL,
    video_id INTEGER NOT NULL,
    position REAL NOT NULL,
    last_watched DATETIME DEFAULT CURRENT_TIMESTAMP,
    UNIQUE(user_id, video_id),
    FOREIGN KEY (user_id) REFERENCES users(user_id),
    FOREIGN KEY (video_id) REFERENCES videos(video_id)
);
```

## UI 디자인

### 모달 레이아웃
```
┌────────────────────────────────┐
│  시청 기록 발견                  │
├────────────────────────────────┤
│  이전에 보던 위치부터            │
│  계속 시청하시겠습니까?          │
│                                │
│  ┌──────────────────────────┐  │
│  │ 저장된 위치  5:23 / 20:13│  │
│  │ ████████░░░░░░░░░░░░ 26%│  │
│  └──────────────────────────┘  │
│                                │
│  [처음부터 보기] [이어보기]      │
│           취소                 │
└────────────────────────────────┘
```

### 스타일
- 배경: 반투명 검은색 오버레이 (bg-black bg-opacity-75)
- 모달: 다크 테마 (bg-gray-900)
- 진행률 바: 빨간색 (bg-red-600)
- 이어보기 버튼: 빨간색 강조 (bg-red-600)
- 처음부터 보기 버튼: 회색 (bg-gray-700)

## 테스트 방법

### 1. 준비
```bash
# 백엔드 실행 (이미 실행 중: 포트 8080)
cd backend
./build.bat
build\dev-windows\Debug\ott_server.exe

# 프론트엔드 실행 (포트 5174로 실행 중)
cd frontend
npm run dev
```

### 2. 테스트 시나리오

**시나리오 1: 새로운 영상**
1. http://localhost:5174 접속
2. admin/admin123로 로그인
3. 영상 클릭
4. 모달 없이 바로 재생 시작 ✓

**시나리오 2: 이어보기**
1. 영상을 중간까지 시청 (예: 30초)
2. 뒤로가기 또는 새로고침
3. 같은 영상 다시 클릭
4. 모달 표시 확인 ✓
5. "이어보기" 클릭
6. 저장된 위치(30초)부터 재생 ✓

**시나리오 3: 처음부터 보기**
1. 시청 기록이 있는 영상 클릭
2. 모달 표시 확인 ✓
3. "처음부터 보기" 클릭
4. 0초부터 재생 ✓

**시나리오 4: 모달 닫기**
1. 시청 기록이 있는 영상 클릭
2. 모달에서 "취소" 클릭 또는 ESC 키
3. 처음부터 재생 ✓

**시나리오 5: 거의 다 본 영상**
1. 영상을 90% 이상 시청
2. 뒤로가기
3. 같은 영상 다시 클릭
4. 모달 표시 안 됨, 바로 재생 ✓

## 향후 개선 사항

### 1. 추천 기능 (사용자 요청사항)
- 시청 기록 기반 추천 알고리즘
- 비슷한 장르/태그의 영상 추천
- "이 영상을 본 사용자가 본 다른 영상" 기능

### 2. UI 개선
- 애니메이션 효과 추가
- 모바일 반응형 최적화
- 다국어 지원 (한국어/영어)

### 3. 기능 확장
- 여러 디바이스 간 시청 위치 동기화
- 시청 기록 삭제 기능
- 시청 기록 통계 (총 시청 시간, 가장 많이 본 장르 등)

## 파일 위치
- 모달 컴포넌트: `frontend/src/components/ContinueWatchingModal.jsx`
- 플레이어: `frontend/src/components/VideoPlayer.jsx`
- 백엔드 API: `backend/src/api.c` (handle_continue_watching_secure)
- DB 스키마: `backend/scripts/schema.sql`

## 현재 상태
✅ 백엔드: 포트 8080에서 실행 중
✅ 프론트엔드: 포트 5174에서 실행 중
✅ 이어보기 모달: 구현 완료
⏳ 테스트: 사용자 테스트 대기 중
