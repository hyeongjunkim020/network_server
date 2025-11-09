# 🎬 OTT Streaming Server

C언어로 구현한 네트워크 기반 OTT 스트리밍 서버입니다.

## ⚡ 빠른 시작

### 1단계: 서버 실행
```batch
run.bat
```

### 2단계: 데이터베이스 설정 (최초 1회)
```batch
setup_database.bat
```

### 3단계: 브라우저 접속
```
http://localhost:8080
```

**그게 전부입니다!** 🎉

## 📋 사전 요구사항

### 필수 설치
1. **MinGW-w64 (GCC)**
   - https://github.com/niXman/mingw-builds-binaries/releases

2. **MySQL Server 8.x**
   - https://dev.mysql.com/downloads/mysql/

## 📁 프로젝트 구조

```
network02/
├── run.bat                    ⭐ 서버 실행
├── setup_database.bat         🗄️ 데이터베이스 초기화
├── setup_env.bat              🔧 환경 감지
├── check_requirements.bat     ✅ 요구사항 체크
│
├── server/                    💻 서버 소스 코드
│   ├── main.c                 - 메인 진입점
│   ├── server.c               - HTTP 서버
│   ├── database.c             - MySQL 연동
│   ├── api.c                  - REST API
│   └── ...
│
├── client/                    🌐 클라이언트 웹 페이지
│   └── index.html
│
├── public/                    📁 정적 파일
│   ├── videos/                - 동영상 파일
│   └── thumbnails/            - 썸네일 이미지
│
├── database/                  🗄️ 데이터베이스
│   ├── schema.sql             - 테이블 스키마
│   └── insert_videos.sql      - 동영상 등록
│
├── docs/                      📖 문서
│   ├── QUICK_START.md
│   ├── SETUP_GUIDE.md
│   └── ...
│
└── scripts/                   🔨 유틸리티 스크립트
    └── ...
```

## 🎯 주요 기능

### 서버 기능 (C 언어)
- ✅ TCP 멀티스레드 서버
- ✅ HTTP/1.1 프로토콜 처리
- ✅ 비디오 스트리밍 (Range 요청 지원)
- ✅ MySQL 데이터베이스 연동
- ✅ 사용자 인증
- ✅ 시청 이력 관리

### 클라이언트 기능
- ✅ 로그인 페이지
- ✅ 비디오 목록 (썸네일)
- ✅ HTML5 비디오 플레이어
- ✅ 이어보기 기능
- ✅ 반응형 UI

## 🔧 사용 방법

### 서버 시작
```batch
run.bat
```

자동으로:
- 환경 감지 및 설정
- 프로젝트 빌드
- MySQL DLL 복사
- MySQL 서버 시작
- OTT 서버 실행

### 데이터베이스 초기화
```batch
setup_database.bat
```

실행 후 MySQL root 비밀번호 입력하면:
- 데이터베이스 생성
- 테이블 생성
- 샘플 동영상 등록

### 새 동영상 추가

1. **동영상 파일 복사**
   ```
   public/videos/영상제목.mp4
   ```

2. **썸네일 이미지 복사**
   ```
   public/thumbnails/영상제목.jpg
   ```

3. **데이터베이스에 등록**
   - `database/insert_videos.sql` 편집
   - 새 INSERT 문 추가
   - `setup_database.bat` 재실행

## 🌐 다른 PC에서 실행

1. **프로젝트 폴더 전체 복사**
2. **새 PC에서 `run.bat` 실행**
3. **끝!**

자동으로 새 PC의 환경을 감지하고 설정합니다.

## 🛠️ 고급 사용

### 수동 빌드
```batch
mingw32-make clean
mingw32-make
```

### 데이터베이스 직접 접속
```batch
mysql -u root -p ott_streaming
```

### 환경 재설정
```batch
del env.conf
run.bat
```

## 📖 상세 문서

- [docs/QUICK_START.md](docs/QUICK_START.md) - 빠른 시작 가이드
- [docs/SETUP_GUIDE.md](docs/SETUP_GUIDE.md) - 상세 설치 방법
- [docs/FINAL_INSTRUCTIONS.md](docs/FINAL_INSTRUCTIONS.md) - 최종 사용 가이드

## 🔐 기본 계정

### 관리자 계정
- **Username**: admin
- **Password**: admin123

### 테스트 계정
- **Username**: user1
- **Password**: user123

## 💻 기술 스택

- **Backend**: C (C11)
- **Database**: MySQL 8.x
- **Network**: Winsock2
- **Frontend**: HTML5, CSS3, JavaScript
- **Protocol**: HTTP/1.1, TCP
- **Build**: MinGW GCC, Make

## 📝 개발 진행 상황

- [x] 프로젝트 구조 생성
- [x] TCP 멀티스레드 서버
- [x] HTTP 요청/응답 처리
- [x] MySQL 데이터베이스 연동
- [x] 사용자 인증 API
- [x] 비디오 스트리밍 (Range 요청)
- [x] 썸네일 처리
- [x] 시청 이력 관리
- [x] 웹 UI
- [x] 자동 환경 감지
- [x] 원클릭 실행
- [ ] 테스트 및 디버깅

## 🎓 제출 정보

- **제출 기한**: 2025년 12월 10일 (금)
- **팀원**: (추가 예정)

---

**Made with ❤️ in C**
