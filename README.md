# OTT Streaming Server - 로컬 개발 가이드

QUIC/HTTP3 기반 OTT 스트리밍 서버 프로젝트입니다.

## 목차

- [빠른 시작](#빠른-시작)
- [Docker로 빌드 및 실행](#docker로-빌드-및-실행)
- [프론트엔드 개발 모드](#프론트엔드-개발-모드)
- [QUIC/HTTP3 테스트](#quichttp3-테스트-로컬)
- [접속 URL 정리](#접속-url-정리)
- [트러블슈팅](#트러블슈팅)

---

## 빠른 시작

처음 한 번은 설정 파일과 DB, 로컬 인증서를 만듭니다. 이 세 가지는 비밀값이 들어가므로 저장소에 넣지 않습니다.

```bash
cp .env.example .env                                            # JWT_SECRET 은 비워 두면 처음 실행 때 만들어짐
sqlite3 data/ott_streaming.db < backend/scripts/schema.sql      # 기본 관리자 admin / admin123 (바로 바꾸세요)
mkcert -install && mkcert -cert-file certs/quic/local/server.crt -key-file certs/quic/local/server.key localhost 127.0.0.1 ::1
cp certs/quic/local/server.crt certs/quic/local/ECC-fullchain.pem && cp certs/quic/local/server.key certs/quic/local/ECC-privkey.pem
```

그다음 Docker와 Docker Compose가 설치되어 있다면, 한 줄 명령어로 전체 스택을 실행할 수 있습니다:

```bash
docker-compose up --build
```

실행 후 http://localhost:4000 으로 접속하세요.

---

## Docker로 빌드 및 실행

### 사전 요구사항

- [Docker Desktop](https://www.docker.com/products/docker-desktop/) 설치
- Docker Compose (Docker Desktop에 포함)

### 전체 스택 실행 (백엔드 + 프론트엔드)

```bash
# 빌드 및 실행
docker-compose up --build

# 백그라운드 실행
docker-compose up --build -d

# 종료
docker-compose down
```

### 백엔드만 실행

```bash
docker-compose up --build backend
```

### 프론트엔드만 실행

```bash
docker-compose up --build frontend
```

> **참고**: 프론트엔드만 실행할 경우 API 호출이 실패합니다. 백엔드가 필요합니다.

### 포트 매핑

| 서비스 | 호스트 포트 | 용도 |
|--------|-------------|------|
| Frontend | 4000 | 웹 UI |
| Backend API | 3009 | HTTP REST API |
| Backend QUIC | 4001 (UDP) | QUIC/HTTP3 스트리밍 |

---

## 프론트엔드 개발 모드

프론트엔드 코드를 수정하며 실시간으로 확인하려면 Vite 개발 서버를 사용하세요.

### 설치 및 실행

```bash
cd frontend
npm install
npm run dev
```

개발 서버가 http://localhost:5173 에서 실행됩니다.

### API 연결 설정

#### 방법 A: 로컬 Docker 백엔드 사용 (기본값)

1. 터미널 1에서 백엔드 실행:
   ```bash
   docker-compose up backend
   ```

2. 터미널 2에서 프론트엔드 개발 서버 실행:
   ```bash
   cd frontend
   npm run dev
   ```

기본적으로 `http://localhost:3009`의 백엔드로 연결됩니다.

#### 방법 B: 배포된 서버 사용

`frontend/.env` 파일을 생성하고 배포된 서버 주소를 설정하세요:

```env
VITE_API_URL=https://your-server-domain.com
```

---

## QUIC/HTTP3 테스트 (로컬)

QUIC 프로토콜로 영상 스트리밍을 테스트하려면 추가 설정이 필요합니다.

### 1단계: 인증서 시스템 설치 (선택)

로컬 개발용 인증서는 "빠른 시작"에서 mkcert로 만든 `certs/quic/local/server.crt` 입니다.

QUIC 스크립트 사용 시 인증서 검증을 우회하므로 이 단계는 **선택사항**입니다.
브라우저 경고 없이 사용하려면 인증서를 시스템에 신뢰 등록하세요.

#### macOS

**방법 1: Finder 사용**

1. Finder에서 프로젝트 폴더 → `certs/quic/local/` 이동
2. `server.crt` 파일 더블클릭
3. **키체인 접근(Keychain Access)** 앱이 열림
4. "로그인" 키체인에 인증서가 추가됨
5. 추가된 인증서(localhost)를 찾아서 더블클릭
6. **신뢰** 섹션 옆 화살표 클릭하여 펼치기
7. **"이 인증서 사용 시"** 드롭다운을 **"항상 신뢰"**로 변경
8. 창 닫기 → Mac 로그인 비밀번호 입력

**방법 2: 터미널 사용**

```bash
# 인증서를 시스템 키체인에 추가 (관리자 권한 필요)
sudo security add-trusted-cert -d -r trustRoot -k /Library/Keychains/System.keychain certs/quic/local/server.crt
```

**설치 확인:**
```bash
# 키체인에서 localhost 인증서 확인
security find-certificate -c "localhost" -a
```

#### Windows

**방법 1: GUI 사용 (인증서 관리자)**

1. `Win + R` 키 → `certmgr.msc` 입력 → Enter
2. 왼쪽 트리에서 **신뢰할 수 있는 루트 인증 기관** 클릭
3. **인증서** 폴더 우클릭
4. **모든 작업** → **가져오기** 선택
5. 인증서 가져오기 마법사:
   - **다음** 클릭
   - **찾아보기** → `certs\quic\local\server.crt` 선택 → **다음**
   - **"모든 인증서를 다음 저장소에 저장"** 선택
   - 저장소: **신뢰할 수 있는 루트 인증 기관** 확인 → **다음**
   - **마침** 클릭
6. 보안 경고 창에서 **예** 클릭

**방법 2: 파일 더블클릭**

1. 탐색기에서 `certs\quic\local\server.crt` 더블클릭
2. **인증서 설치** 버튼 클릭
3. 저장소 위치: **현재 사용자** 또는 **로컬 컴퓨터** 선택 → **다음**
4. **"모든 인증서를 다음 저장소에 저장"** 선택
5. **찾아보기** → **신뢰할 수 있는 루트 인증 기관** 선택 → **확인**
6. **다음** → **마침**
7. 보안 경고에서 **예** 클릭

**방법 3: PowerShell 사용 (관리자 권한)**

```powershell
# PowerShell을 관리자 권한으로 실행 후
Import-Certificate -FilePath "certs\quic\local\server.crt" -CertStoreLocation Cert:\LocalMachine\Root
```

**설치 확인:**
```powershell
# 설치된 인증서 확인
Get-ChildItem Cert:\LocalMachine\Root | Where-Object { $_.Subject -like "*localhost*" }
```

#### 인증서 제거 방법

**macOS:**
```bash
# 키체인 접근 앱에서 localhost 검색 후 삭제
# 또는 터미널에서:
sudo security delete-certificate -c "localhost" /Library/Keychains/System.keychain
```

**Windows:**
1. `certmgr.msc` 실행
2. 신뢰할 수 있는 루트 인증 기관 → 인증서
3. localhost 인증서 찾아서 우클릭 → 삭제

### 2단계: Chrome으로 QUIC 테스트

#### 방법 A: 스크립트 사용 (권장)

미리 설정된 스크립트를 사용하면 Chrome이 QUIC 테스트 모드로 실행됩니다.

**macOS / Windows (Git Bash) / Linux:**
```bash
./scripts/chrome-start.sh
```

> **참고**: Windows에서는 [Git for Windows](https://git-scm.com/)의 Git Bash에서 실행하세요. OpenSSL이 포함되어 있습니다.

#### 방법 B: Chrome 플래그 수동 설정

1. Chrome 주소창에 `chrome://flags` 입력
2. 다음 플래그를 검색하여 설정:
   - `#enable-quic` → **Enabled**
3. Chrome 재시작

그 후 Chrome을 다음 플래그와 함께 실행:

```bash
# macOS
"/Applications/Google Chrome.app/Contents/MacOS/Google Chrome" \
    --enable-quic \
    --quic-version=h3 \
    --origin-to-force-quic-on=localhost:4001 \
    --ignore-certificate-errors-spki-list="<SPKI_HASH>" \
    http://localhost:4000
```

> `<SPKI_HASH>`는 인증서의 SPKI 해시값입니다. 스크립트를 사용하면 자동으로 계산됩니다.

### 3단계: QUIC 연결 확인

1. 영상 재생 시작
2. **F12** 또는 우클릭 → **검사**로 DevTools 열기
3. **Network** 탭 선택
4. **Protocol** 열 확인 (없으면 열 헤더 우클릭 후 Protocol 추가)
5. 영상 요청의 Protocol이 **h3**이면 QUIC 연결 성공

---

## 접속 URL 정리

### Docker 환경

| 용도 | URL |
|------|-----|
| 웹 UI | http://localhost:4000 |
| REST API | http://localhost:3009/api |
| QUIC 스트리밍 | https://localhost:4001 |

### 프론트엔드 개발 모드

| 용도 | URL |
|------|-----|
| Vite 개발 서버 | http://localhost:5173 |
| REST API (프록시) | http://localhost:5173/api → localhost:3009 |

---

## 트러블슈팅

### Docker 빌드 실패

```bash
# Docker 캐시 삭제 후 재빌드
docker-compose down
docker system prune -f
docker-compose up --build
```

### 포트 충돌

이미 사용 중인 포트가 있다면 `.env` 파일에서 포트를 변경하세요:

```env
HOST_API_PORT=3010      # 기본값: 3009
HOST_QUIC_PORT=4002     # 기본값: 4001
HOST_FRONTEND_PORT=4001 # 기본값: 4000
```

### npm install 실패 (Windows)

```bash
# npm 캐시 삭제
npm cache clean --force

# node_modules 삭제 후 재설치
rm -rf node_modules
npm install
```

### QUIC 연결 안됨

1. Docker 백엔드가 실행 중인지 확인
2. 인증서가 시스템에 신뢰되어 있는지 확인
3. Chrome을 QUIC 스크립트로 실행했는지 확인
4. 방화벽에서 UDP 4001 포트가 열려있는지 확인

### 스크립트 실행 권한 (macOS/Linux)

```bash
chmod +x scripts/*.sh
```

---

## 기술 스택

- **Backend**: C (ngtcp2, nghttp3, QuicTLS)
- **Frontend**: React + Vite + Tailwind CSS
- **Protocol**: HTTP/1.1, HTTP/3 (QUIC)
- **Database**: SQLite
- **Container**: Docker + Docker Compose
