# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## 📺 프로젝트 개요
OTT 영상 스트리밍 서버 - 크로스플랫폼 C 백엔드와 React 프론트엔드로 구성된 비디오 스트리밍 플랫폼

## 🛠 기술 스택

### Backend (순수 C11)
- **언어**: C11 (크로스플랫폼)
- **웹 서버**: 자체 구현 HTTP 서버
- **QUIC/HTTP3**: ngtcp2 + nghttp3 (선택사항, `-DENABLE_QUIC=ON`)
- **데이터베이스**: SQLite3 (WAL 모드)
- **인증**: JWT (OpenSSL HMAC-SHA256)
- **암호화**: bcrypt (자체 구현, $2b$ 형식)
- **JSON**: cJSON 라이브러리
- **스레드 풀**: 10개 워커 스레드
- **DB 연결 풀**: 5개 연결
- **빌드**: CMake 3.10+

### Frontend (React 18)
- **프레임워크**: React 18 + React Router v6
- **빌드 도구**: Vite 5.3
- **스타일링**: TailwindCSS 3.4
- **HTTP 클라이언트**: Axios
- **개발 서버**: Vite Dev Server (HMR 지원)

## 🚀 빠른 시작

### 전체 시스템 실행 (권장)
```bash
# 백엔드와 프론트엔드 동시 실행
./start.sh

# 접속 주소
# 프론트엔드: http://localhost:5173
# 백엔드 HTTP API: http://localhost:19080/api
# 백엔드 QUIC: https://localhost:19443 (QUIC 활성화 시)
```

### 개별 실행

#### Backend (macOS/Linux)
```bash
cd backend
./build.sh                        # dev 빌드
./build/dev-unix/ott_server      # 실행

# 또는 release 빌드
./build.sh release
./build/release-unix/ott_server
```

#### Backend (Windows)
```cmd
cd backend
build.bat                         # dev 빌드
build\dev-windows\Debug\ott_server.exe

# 또는 release 빌드
build.bat release
build\release-windows\Release\ott_server.exe
```

#### Frontend
```bash
cd frontend
npm install     # 처음 한 번만
npm run dev     # http://localhost:5173
npm run build   # 프로덕션 빌드
```

## 🎨 프론트엔드 아키텍처

### 라우팅 구조 (`src/App.jsx`)
```
/              → 로그인 페이지 (LoginRedirect)
/videos        → 비디오 목록 (ProtectedRoute)
/player/:id    → 비디오 플레이어 (ProtectedRoute)
/files         → 파일 관리자 (ProtectedRoute)
/upload        → 업로드 페이지 (ProtectedRoute, 관리자 전용)
```

### 주요 컴포넌트 (`src/components/`)
- **Login.jsx**: JWT 로그인, localStorage 토큰 저장
- **VideoList.jsx**: 비디오 목록, 이어보기 섹션, 관리자 기능
- **VideoPlayer.jsx**: HTML5 플레이어, 시청 위치 저장, 추천 시스템
- **Upload.jsx**: 드래그앤드롭 업로드, YouTube 다운로드
- **FileManager.jsx**: 파일 시스템 탐색, 통계 표시

### API 서비스 (`src/services/`)
- **api.js**: Axios 인스턴스, 인터셉터, API 모듈
- **auth.js**: JWT 토큰 관리, 자동 갱신 (만료 5분 전)
- **config.js**: 중앙 설정 관리

### 인증 플로우
1. 로그인 → JWT 토큰 수신
2. localStorage에 토큰/사용자 정보 저장
3. Axios 인터셉터로 자동 Authorization 헤더 추가
4. 401 응답 시 자동 로그아웃
5. 토큰 만료 5분 전 자동 갱신

## ⚙️ 백엔드 아키텍처

### 핵심 구조 (`backend/src/`)
```
main.c              → 진입점, 시그널 처리
server.c/h          → HTTP 서버, 요청 처리
api.c/h             → API 라우팅 및 핸들러
auth.c/h            → JWT 인증, 세션 관리
database.c/h        → SQLite 데이터베이스 레이어
db_pool.c/h         → DB 연결 풀 (5개)
thread_pool.c/h     → 스레드 풀 (10개)
multipart.c         → 파일 업로드 처리
thumbnail.c/h       → FFmpeg 썸네일 생성
bcrypt/             → bcrypt 구현 (자체)
platform/           → 크로스플랫폼 추상화
├── platform_network.c/h   → 소켓, epoll/select
├── platform_thread.c/h    → 스레드, 뮤텍스
├── platform_fs.c/h        → 파일시스템
└── platform_process.c/h   → 프로세스 (FFmpeg)
```

### 스레드 모델
- **메인 스레드**: 소켓 accept, 작업 큐 추가
- **워커 스레드**: 10개, 클라이언트 요청 처리
- **작업 큐**: 100개 크기, 뮤텍스/조건변수 동기화
- **세션 정리**: 1시간마다 만료 세션 제거

## 🌐 QUIC/HTTP3 지원 (선택사항)

### QUIC 의존성 설치
```bash
# macOS
brew install libngtcp2 libnghttp3

# Linux
sudo apt-get install libngtcp2-dev libnghttp3-dev
```

### QUIC 활성화 빌드
```bash
cd backend
./build.sh dev -DENABLE_QUIC=ON
./build/dev-unix/ott_server
```

### QUIC 아키텍처 (`backend/src/quic/`)
```
quic_server.c/h      → QUIC 서버 메인 루프, UDP 소켓, 이벤트 처리
quic_connection.c    → 연결 관리, 상태 머신
quic_stream.c        → 스트림 생성/관리
quic_crypto.c/h      → TLS 1.3 핸드셰이크, 암호화
http3_handler.c/h    → HTTP/3 요청/응답 처리
```

### 플랫폼 추상화
- `platform_quic.c/h` - ngtcp2/nghttp3 크로스플랫폼 래퍼

### QUIC 연결 방식
- **기본**: QUIC(UDP) 우선 연결 시도
- **폴백**: QUIC 실패 시 자동으로 TCP(HTTP/1.1)로 전환
- **포트**: HTTP `19080`, QUIC `19443`

### QUIC 설정 (`backend/.env`)
```env
QUIC_ENABLED=true
QUIC_PORT=19443
QUIC_CERT_PATH=../certs/server.crt
QUIC_KEY_PATH=../certs/server.key
QUIC_IDLE_TIMEOUT=30000
QUIC_MAX_STREAMS=100
QUIC_ENABLE_0RTT=true
QUIC_CONGESTION_CONTROL=bbr
QUIC_ENABLE_MIGRATION=true
```

## 📡 API 엔드포인트

### 인증
- `POST /api/login` - 로그인 (JWT 토큰 발급)
- `POST /api/register` - 회원가입
- `POST /api/logout` - 로그아웃

### 비디오
- `GET /api/videos` - 비디오 목록
- `GET /api/video/:id` - 비디오 정보
- `DELETE /api/video/:id` - 삭제 (관리자)
- `PUT /api/video/:id/rename` - 이름 변경 (관리자)
- `GET /stream/:id` - 비디오 스트리밍 (Range 지원)

### 시청 기록
- `POST /api/watch-history` - 시청 위치 저장
- `GET /api/watch-history/:userId` - 시청 이력
- `GET /api/continue-watching` - 이어보기 목록

### 업로드
- `POST /api/upload` - 파일 업로드 (multipart/form-data)
- `POST /api/upload/youtube` - YouTube 다운로드

### 파일 관리
- `GET /api/files` - 파일 목록
- `GET /api/files/stats` - 통계 정보

## 💾 데이터베이스 스키마

### users 테이블
```sql
user_id INTEGER PRIMARY KEY
username TEXT UNIQUE NOT NULL
password TEXT NOT NULL        -- bcrypt 해시
email TEXT UNIQUE
is_admin BOOLEAN DEFAULT 0
created_at DATETIME DEFAULT CURRENT_TIMESTAMP
```

### videos 테이블
```sql
video_id INTEGER PRIMARY KEY
title TEXT NOT NULL
file_path TEXT NOT NULL
thumbnail_path TEXT
duration REAL
file_size INTEGER
upload_date DATETIME DEFAULT CURRENT_TIMESTAMP
view_count INTEGER DEFAULT 0
```

### watch_history 테이블
```sql
id INTEGER PRIMARY KEY
user_id INTEGER NOT NULL
video_id INTEGER NOT NULL
position REAL NOT NULL
last_watched DATETIME DEFAULT CURRENT_TIMESTAMP
UNIQUE(user_id, video_id)    -- 사용자당 비디오별 1개 기록
FOREIGN KEY (user_id) REFERENCES users(user_id)
FOREIGN KEY (video_id) REFERENCES videos(video_id)
```

### sessions 테이블
```sql
session_id TEXT PRIMARY KEY
user_id INTEGER NOT NULL
created_at DATETIME DEFAULT CURRENT_TIMESTAMP
expires_at DATETIME NOT NULL
FOREIGN KEY (user_id) REFERENCES users(user_id)
```

### DB 초기화
```bash
sqlite3 data/ott_streaming.db < backend/scripts/schema.sql
```

## 🔧 환경 설정

### Backend (`backend/.env`)
```env
# 서버 설정
SERVER_PORT=19080
SERVER_HOST=0.0.0.0
MAX_CLIENTS=100
BUFFER_SIZE=4096

# JWT 설정
JWT_SECRET=your_super_secret_jwt_key_change_this_in_production_minimum_32_chars
JWT_EXPIRY=24h
BCRYPT_ROUNDS=10

# 데이터베이스
SQLITE_DB_PATH=../data/ott_streaming.db
DB_POOL_SIZE=10

# 파일 저장
UPLOAD_DIR=../public/videos
THUMBNAIL_DIR=../public/thumbnails
MAX_FILE_SIZE=2147483648  # 2GB
ALLOWED_EXTENSIONS=mp4,webm,mkv,avi,mov

# CORS
CORS_ORIGIN=http://localhost:5173
CORS_METHODS=GET,POST,PUT,DELETE,OPTIONS
CORS_CREDENTIALS=true

# 보안 헤더
CSP_POLICY=default-src 'self'; script-src 'self' 'unsafe-inline'
X_FRAME_OPTIONS=DENY
X_CONTENT_TYPE_OPTIONS=nosniff
X_XSS_PROTECTION=1; mode=block

# FFmpeg
FFMPEG_PATH=ffmpeg
FFPROBE_PATH=ffprobe
THUMBNAIL_TIME_OFFSET=10

# 세션
SESSION_TIMEOUT=86400      # 24시간
SESSION_CLEANUP_INTERVAL=3600  # 1시간

# Rate Limiting
RATE_LIMIT_WINDOW=900
RATE_LIMIT_MAX_REQUESTS=100

# 로그
LOG_LEVEL=info
LOG_FILE=../logs/server.log
LOG_MAX_SIZE=10485760
LOG_BACKUP_COUNT=5
```

### Frontend (`frontend/.env`)
```env
VITE_API_URL=http://localhost:19080
VITE_QUIC_URL=https://localhost:19443
VITE_API_TIMEOUT=30000
VITE_PORT=5173
VITE_MAX_UPLOAD_SIZE=2147483648
VITE_ALLOWED_FORMATS=mp4,mkv,avi,mov,webm
VITE_ITEMS_PER_PAGE=20
VITE_SAVE_INTERVAL=10000
VITE_ENABLE_RECOMMENDATIONS=false
VITE_ENABLE_ADMIN=true
```

### Vite Proxy 설정 (`vite.config.js`)
```javascript
proxy: {
  '/api': {
    target: 'http://localhost:19080',
    changeOrigin: true
  },
  '/stream': {
    target: 'http://localhost:19080',
    changeOrigin: true
  },
  '/public': {
    target: 'http://localhost:19080',
    changeOrigin: true
  }
}
```

## 🏗 빌드 시스템

### CMake Presets (`backend/CMakePresets.json`)
- `dev` - 기본 Debug 빌드
- `release` - Release 빌드
- `dev-unix` - Unix/macOS Debug
- `release-unix` - Unix/macOS Release
- `dev-windows` - Windows Debug (Visual Studio)
- `release-windows` - Windows Release

### 빌드 출력 경로
```
macOS/Linux:
  dev     → backend/build/dev-unix/ott_server
  release → backend/build/release-unix/ott_server

Windows:
  dev     → backend/build/dev-windows/Debug/ott_server.exe
  release → backend/build/release-windows/Release/ott_server.exe
```

### 클린 빌드
```bash
# Unix/macOS
cd backend
./build.sh dev clean

# Windows
cd backend
build.bat dev clean
```

## 🧪 테스트

### API 테스트 스크립트 (`backend/scripts/test/`)
```bash
./test_jwt.sh          # JWT 인증 테스트
./test_jwt_simple.sh   # 간단한 JWT 테스트
./test_jwt_debug.sh    # JWT 디버깅
./test_new_apis.sh     # 새 API 엔드포인트 테스트
./test_range.sh        # Range 요청 스트리밍 테스트
./load_test.sh         # 부하 테스트
```

### 테스트용 HTML
- `test_video_player.html` - 비디오 플레이어 테스트 페이지

## 💻 개발 워크플로우

### Frontend 개발
```bash
cd frontend
npm run dev    # HMR 지원, 자동 리로드
# 코드 수정 → 즉시 반영
```

### Backend 개발
```bash
cd backend
./build.sh                        # 빌드
./build/dev-unix/ott_server      # 실행
# 코드 수정 → 재빌드 → 재시작 필요
```

### 전체 시스템 디버깅
```bash
# 터미널 1: 백엔드
cd backend && ./build.sh && ./build/dev-unix/ott_server

# 터미널 2: 프론트엔드
cd frontend && npm run dev

# 터미널 3: 로그 모니터링
tail -f logs/server.log
```

## ⚡ 특수 기능

### 비디오 스트리밍
- HTTP Range 요청 지원 (206 Partial Content)
- 청크 단위 전송
- 시크(seek) 지원
- MIME 타입 자동 감지

### JWT 토큰 관리
- 만료 5분 전 자동 갱신
- localStorage 저장
- Axios 인터셉터 자동 헤더 추가
- 401 에러 시 자동 로그아웃

### 시청 위치 저장
- 5초마다 자동 저장
- 이어보기 목록 제공
- 사용자별 시청 기록

### 썸네일 생성
- FFmpeg 사용
- 10초 지점 추출
- 자동 생성 및 캐싱

### YouTube 다운로드
- yt-dlp 사용 (설치 필요)
- 관리자 권한 필요
- 자동 메타데이터 추출

## 🐛 문제 해결

### 포트 충돌
```bash
# 19080 포트 사용 중인 프로세스 종료 (HTTP)
lsof -ti:19080 | xargs kill -9

# 19443 포트 사용 중인 프로세스 종료 (QUIC)
lsof -ti:19443 | xargs kill -9

# 5173 포트 사용 중인 프로세스 종료 (Frontend)
lsof -ti:5173 | xargs kill -9
```

### CMake 오류
```bash
# macOS
brew install cmake

# Linux
sudo apt-get install cmake

# Windows
winget install Kitware.CMake
```

### 의존성 오류
```bash
# macOS
brew install sqlite3 openssl@3 cjson ffmpeg

# Linux
sudo apt-get install libsqlite3-dev libssl-dev libcjson-dev ffmpeg

# Windows
# Visual Studio 또는 vcpkg 사용
```

### CORS 오류
- `backend/.env`의 `CORS_ORIGIN` 확인
- 프론트엔드 URL과 일치하는지 확인

### bcrypt 오류
- `$2b$` 형식 사용
- 일부 시스템은 `$2a$` 필요할 수 있음
- `BCRYPT_ROUNDS=10` 권장

## 📊 성능 및 제한사항

### 시스템 제한
- **최대 동시 접속**: 100 (MAX_CLIENTS)
- **파일 크기 제한**: 2GB (MAX_FILE_SIZE)
- **업로드 형식**: mp4, mkv, avi, mov, webm
- **버퍼 크기**: 4KB (BUFFER_SIZE)

### 리소스 풀
- **스레드 풀**: 10개 워커 스레드
- **작업 큐**: 100개 크기
- **DB 연결 풀**: 5개 연결
- **DB busy timeout**: 5초

### 세션 관리
- **세션 타임아웃**: 24시간
- **정리 주기**: 1시간
- **JWT 만료**: 24시간

## 🔒 보안 고려사항

### 필수 변경 사항 (프로덕션)
1. `JWT_SECRET` 변경 (최소 32자)
2. 기본 관리자 비밀번호 변경 (admin/admin123)
3. `CORS_ORIGIN`을 실제 도메인으로 변경
4. HTTPS 적용

### 보안 헤더
- Content-Security-Policy
- X-Frame-Options: DENY
- X-Content-Type-Options: nosniff
- X-XSS-Protection: 1; mode=block

### 입력 검증
- SQL 인젝션 방지 (Prepared Statements)
- 파일명 sanitization
- 경로 traversal 방지
- 파일 타입 검증

## 🌍 플랫폼별 차이점

### macOS
- Homebrew 경로: `/opt/homebrew/opt/`
- OpenSSL 경로 하드코딩
- cJSON 경로 하드코딩

### Windows
- Visual Studio 2022 필요
- Winsock2 초기화 필수
- 경로 구분자 `\` 사용
- `.exe` 확장자

### Linux
- 표준 시스템 경로 사용
- systemd 서비스 가능
- 패키지 매니저로 의존성 설치

## 📝 기본 인증 정보
- **관리자**: admin / admin123
- **일반 사용자**: 회원가입 필요

## 🎯 주의사항
- 백엔드는 순수 C로만 구현 (Node.js 미사용)
- 프로덕션에서는 반드시 JWT_SECRET 변경
- FFmpeg 설치 필수 (썸네일 생성)
- SQLite WAL 모드 사용 (-shm, -wal 파일 생성)