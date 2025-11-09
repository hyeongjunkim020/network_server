# 🎬 OTT Streaming Server - 이식 가능 버전

다른 PC에서도 **즉시 실행 가능**한 OTT 스트리밍 서버입니다.

## ⚡ 빠른 시작 (새로운 PC에서)

### 자동 설치 (권장)

```batch
START_HERE.bat
```

이 스크립트 하나로 모든 것이 자동으로 완료됩니다!

### 수동 설치

```batch
# 1. 요구사항 확인
check_requirements.bat

# 2. 환경 감지
setup_env.bat

# 3. 서버 실행
run.bat
```

## 📋 필수 요구사항

### 설치가 필요한 프로그램

1. **MinGW-w64 (GCC 컴파일러)**
   - 다운로드: https://github.com/niXman/mingw-builds-binaries/releases
   - 권장 버전: x86_64-14.2.0-release-win32-seh
   - 설치 경로: `C:\mingw64` (또는 PATH에 추가)

2. **MySQL 8.x**
   - 다운로드: https://dev.mysql.com/downloads/mysql/
   - 권장 버전: MySQL Community Server 8.4
   - 설치 시 root 비밀번호를 비워두세요 (또는 설정 수정)

### 자동으로 처리되는 것들

- ✅ 경로 자동 감지
- ✅ 환경 설정 생성
- ✅ 빌드 시스템 구성
- ✅ 의존성 확인

## 📁 프로젝트 파일 구조

```
network02/
├── START_HERE.bat          ⭐ 여기서 시작!
├── check_requirements.bat  📋 시스템 요구사항 체크
├── setup_env.bat            🔧 환경 자동 감지
├── run.bat                  ▶️  서버 실행
├── Makefile                 🔨 빌드 설정 (동적)
├── SETUP_GUIDE.md          📖 상세 가이드
├── .gitignore              🚫 Git 제외 파일
│
├── env.conf                ⚙️  환경 설정 (자동 생성, PC별)
├── env.conf.mk             ⚙️  Makefile용 (자동 생성, PC별)
│
├── server/                  💻 서버 소스 코드
├── client/                  🌐 클라이언트 웹 페이지
├── config/                  ⚙️  설정 파일
├── database/               🗄️  데이터베이스 스크립트
└── public/                  📁 정적 파일
```

## 🔄 다른 PC로 이동하는 방법

### 1️⃣ 프로젝트 복사

```batch
# 전체 폴더를 복사 (USB, 네트워크 드라이브 등)
# env.conf와 env.conf.mk는 복사하지 않아도 됨 (자동 생성됨)
```

### 2️⃣ 새 PC에서 실행

```batch
# 프로젝트 폴더로 이동
cd network02

# 자동 설치 실행
START_HERE.bat
```

끝! 🎉

## 🛠️ 주요 스크립트 설명

| 파일 | 기능 | 언제 사용? |
|------|------|-----------|
| `START_HERE.bat` | 전체 설치 자동화 | 새로운 PC에서 처음 실행 |
| `check_requirements.bat` | 시스템 체크 | 요구사항 확인이 필요할 때 |
| `setup_env.bat` | 환경 감지 및 설정 | MySQL 재설치 후 등 |
| `run.bat` | 서버 실행 | 서버를 시작할 때 |
| `convert_env.bat` | 설정 변환 | 자동으로 호출됨 |

## ⚙️ 환경 설정 파일 (env.conf)

이 파일은 **각 PC에서 자동으로 생성**됩니다:

```ini
GCC_BIN=C:\mingw64\bin
MYSQL_BIN=C:\Program Files\MySQL\MySQL Server 8.4\bin
MYSQL_INCLUDE=C:\Program Files\MySQL\MySQL Server 8.4\include
MYSQL_LIB=C:\Program Files\MySQL\MySQL Server 8.4\lib
MYSQL_DATA=C:\mysql_data
PROJECT_DIR=C:\Users\...\network02
```

### 설정 재생성 방법

```batch
# env.conf 삭제
del env.conf
del env.conf.mk

# 환경 재감지
setup_env.bat
```

## 🔍 문제 해결

### "GCC not found" 에러

**원인:** MinGW가 설치되지 않았거나 경로를 찾을 수 없음

**해결:**
1. MinGW-w64 설치: https://github.com/niXman/mingw-builds-binaries/releases
2. `C:\mingw64\bin`에 설치 또는 PATH에 추가
3. `setup_env.bat` 재실행

### "MySQL not found" 에러

**원인:** MySQL이 설치되지 않았거나 경로를 찾을 수 없음

**해결:**
1. MySQL 설치: https://dev.mysql.com/downloads/mysql/
2. 설치 경로 확인: `C:\Program Files\MySQL\...`
3. `setup_env.bat` 재실행

### "mysql.h: No such file or directory" 빌드 에러

**원인:** MySQL include 경로가 잘못됨

**해결:**
```batch
# MySQL 설치 경로 확인
dir "C:\Program Files\MySQL\MySQL Server 8.4\include"

# mysql.h가 있는지 확인
dir "C:\Program Files\MySQL\MySQL Server 8.4\include\mysql.h"

# 환경 재설정
del env.conf env.conf.mk
setup_env.bat
```

### "env.conf not found" 에러

**원인:** 환경이 설정되지 않음

**해결:**
```batch
setup_env.bat
```

### 빌드는 되는데 실행이 안 됨

**원인:** MySQL 서버가 실행 중이 아니거나 데이터베이스가 없음

**해결:**
```batch
# MySQL 서버 시작 (run.bat이 자동으로 함)
# 데이터베이스 초기화
cd database
mysql -u root < init.sql
```

## 🎓 고급 사용법

### 수동 빌드

```batch
# 환경 로드
setup_env.bat

# PATH 설정 (자동)
# 빌드
mingw32-make clean
mingw32-make
```

### 서버만 실행 (빌드 없이)

```batch
run.bat
```

### 전체 재빌드

```batch
mingw32-make rebuild
```

### 개발 모드

```batch
# 소스 수정 후
mingw32-make clean
mingw32-make

# 서버 재시작
run.bat
```

## 📊 시스템 요구사항 상세

### 최소 사양
- Windows 10 이상
- 2GB RAM
- 500MB 디스크 여유 공간
- 인터넷 연결 (의존성 다운로드 시)

### 권장 사양
- Windows 11
- 4GB RAM
- 2GB 디스크 여유 공간

## 🔐 보안 참고사항

- 기본 설정에서 MySQL root 비밀번호가 없음
- 프로덕션 환경에서는 반드시 비밀번호 설정 필요
- [config/server.conf](config/server.conf)에서 DB_PASS 수정

## 📝 라이선스 및 기여

이 프로젝트는 교육 목적으로 만들어졌습니다.

## 💡 팁

### Git으로 관리하기

```batch
# .gitignore에 자동으로 제외됨:
# - env.conf (PC별 설정)
# - env.conf.mk (자동 생성)
# - build/ (빌드 산출물)
# - bin/ (실행 파일)

# 안전하게 커밋 가능:
git add .
git commit -m "OTT server portable version"
git push
```

### 여러 PC에서 개발

1. **PC A에서 작업**
   ```batch
   setup_env.bat
   # 개발...
   git commit -am "Add feature"
   git push
   ```

2. **PC B에서 계속**
   ```batch
   git pull
   setup_env.bat  # PC B의 환경 감지
   mingw32-make
   run.bat
   ```

## 🎉 완료!

모든 설정이 완료되었습니다. 즐거운 개발 되세요!

---

**문제가 발생하면?**
1. `check_requirements.bat` 실행
2. `SETUP_GUIDE.md` 참조
3. 에러 메시지 확인
