# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## Project Overview

HOFLEX - QUIC/HTTP3 기반 OTT 스트리밍 서버

- **Backend**: C (CMake, ngtcp2, nghttp3, QuicTLS, SQLite)
- **Frontend**: React 18 + Vite + Tailwind CSS
- **Deployment**: Docker + Docker Compose + Synology NAS

## Build & Run Commands

```bash
# 전체 스택 실행 (로컬)
docker-compose up --build

# 백엔드만 실행
docker-compose up --build backend

# 프론트엔드 개발 (HMR, localhost:5173)
cd frontend && npm install && npm run dev

# 린트
cd frontend && npm run lint

# 프로덕션 배포
./scripts/deploy-backend.sh
./scripts/deploy-frontend.sh
```

## Network Architecture

### Port Mapping

**로컬 환경:**
| 서비스 | 컨테이너 포트 | 호스트 포트 | 프로토콜 |
|--------|-------------|------------|----------|
| Frontend (Nginx) | 3000 | 4000 | HTTP |
| Backend API | 3001 | 3009 | HTTP/1.1 |
| QUIC Streaming | 3002 | 4001 | UDP |

**프로덕션 (Synology NAS):**
| 서비스 | 호스트 포트 | 외부 도메인 |
|--------|------------|-------------|
| Frontend | 4000 | hoflex.hibiscus.biz |
| Backend API | 3009 | streamingapi.hibiscus.biz |
| QUIC | 4001/UDP | quicstreamingapi.hibiscus.biz:4001 |

### Reverse Proxy Structure

```
인터넷
    │
    ├─ [Cloudflare 프록시 🟠] ─────────────────────────────────┐
    │   ├─ hoflex.hibiscus.biz:443                            │
    │   └─ streamingapi.hibiscus.biz:443                      │
    │                 ↓                                        │
    │         Synology NAS Reverse Proxy                      │
    │             ├─ :443 → localhost:4000 (Frontend)         │
    │             └─ :443 → localhost:3009 (HTTP API)         │
    │                                                          │
    └─ [Cloudflare DNS Only 🔘] ──────────────────────────────┘
        └─ quicstreamingapi.hibiscus.biz:4001/UDP
                      ↓ (직통)
              Synology NAS 포트포워딩
                  └─ :4001/UDP → localhost:4001 (QUIC)
```

**주의**:
- Frontend/API: Cloudflare 주황 구름(🟠) → 프록시 활성화 (DDoS 보호, 캐싱)
- QUIC: Cloudflare 회색 구름(🔘) → DNS Only, UDP 직통 (Cloudflare는 UDP 프록시 미지원)

### QUIC Connection Flow

```
1. 클라이언트 → HTTP API (streamingapi.hibiscus.biz:443)
                 ↓
2. 백엔드 응답에 Alt-Svc 헤더 포함
   Alt-Svc: h3=":4001"; ma=86400
                 ↓
3. 브라우저가 QUIC 지원 감지, 영상 스트리밍 시 QUIC URL로 연결
   CONFIG.QUIC_URL (quicstreamingapi.hibiscus.biz:4001)
                 ↓
4. QUIC 연결 실패 시 TCP(HTTP/1.1) 폴백 (최대 2회 재시도)
```

**관련 코드:**
- `backend/src/api.c:662-674` - Alt-Svc 헤더 추가
- `backend/src/server.c:477-490` - add_alt_svc_header 함수
- `frontend/src/components/VideoPlayer.jsx:134-146` - QUIC 우선, TCP 폴백 로직

## Certificate Configuration

**로컬 개발 (자체 서명):**
```
certs/quic/local/
├── server.crt    # 서버 인증서
├── server.key    # 개인 키
└── rootCA.pem    # 루트 CA
```

Chrome QUIC 테스트: `./scripts/chrome-start.sh` (SPKI 해시 자동 계산)

**프로덕션 (ECC 인증서):**
```
NAS: /volume1/docker/hoflix/certs/quic/
├── ECC-cert.pem
└── ECC-privkey.pem
```

환경변수로 경로 지정:
- `QUIC_CERT_PATH=/certs/ECC-cert.pem`
- `QUIC_KEY_PATH=/certs/ECC-privkey.pem`

## Deployment Pipeline

```
로컬 개발 머신
    ↓ docker buildx build --platform linux/amd64
Docker Hub (myosotis0504/hoflix-backend, myosotis0504/hoflix-frontend)
    ↓ SSH (NAS)
Synology NAS
    ↓ docker compose -f docker-compose.prod.yml pull && up -d
컨테이너 실행 (ott-backend, ott-frontend)
```

## Key Configuration Files

| 파일 | 용도 |
|------|------|
| `.env` | 환경변수 (포트, JWT_SECRET, DB 경로, CORS) |
| `docker-compose.yml` | 로컬 개발용 |
| `docker-compose.prod.yml` | 프로덕션 배포용 |
| `frontend/src/config.js` | 프론트엔드 설정 (VITE_API_URL, VITE_QUIC_URL) |
| `backend/src/config.h` | 백엔드 기본 설정 |
| `docker/nginx.conf` | 프론트엔드 Nginx SPA 라우팅 |

## Architecture Overview

### Backend (C)

```
backend/src/
├── server.c          # HTTP 서버 메인, Alt-Svc 헤더 추가
├── api.c             # REST API 엔드포인트 (인증, 비디오, 관리자)
├── auth.c            # JWT 토큰 검증, 세션 관리, Bcrypt 해싱
├── database.c        # SQLite 스키마, CRUD 연산
├── db_pool.c         # SQLite 연결 풀 (기본 10개)
├── multipart.c       # 파일 업로드 (멀티파트 폼 파싱)
├── platform/         # 크로스 플랫폼 추상화 (Windows/macOS/Linux)
└── quic/             # QUIC/HTTP3 구현 (조건부: -DENABLE_QUIC=ON)
    ├── quic_server.c
    ├── http3_handler.c
    └── quic_connection.c
```

**빌드 플래그:**
- `ENABLE_QUIC=ON`: QUIC/HTTP3 지원 활성화
- CMake가 QuicTLS, ngtcp2, nghttp3 자동 감지

### Frontend (React)

```
frontend/src/
├── App.jsx                    # 메인 라우팅
├── config.js                  # 환경설정 (API_BASE_URL, QUIC_URL)
├── components/
│   ├── VideoPlayer.jsx        # QUIC 우선, TCP 폴백 스트리밍
│   ├── VideoList.jsx          # 비디오 그리드
│   ├── Login.jsx / Register.jsx
│   └── admin/                 # 관리자 대시보드
└── services/
    ├── api.js                 # API 호출 래퍼
    └── axiosClient.js         # Axios 인스턴스
```

## Environment Variables (.env)

**핵심 설정:**
```bash
# 포트
SERVER_PORT=3001          # 백엔드 내부 포트
QUIC_PORT=3002            # QUIC 내부 포트
HOST_API_PORT=3009        # 호스트 노출 API 포트
HOST_QUIC_PORT=4001       # 호스트 노출 QUIC 포트

# 프론트엔드 빌드 시 주입
VITE_API_URL=http://localhost:3009
VITE_QUIC_URL=https://localhost:4001

# 프로덕션 오버라이드 (docker-compose.prod.yml)
CORS_ORIGIN=https://hoflex.hibiscus.biz
QUIC_ALT_SVC_PORT=4001    # Alt-Svc 헤더에 사용할 외부 포트
```

## Testing QUIC Locally

1. Docker 백엔드 실행: `docker-compose up backend`
2. Chrome QUIC 모드 실행: `./scripts/chrome-start.sh`
3. http://localhost:4000 접속
4. DevTools Network 탭 → Protocol 열 → `h3` 확인
