# OTT Streaming Server - 이식 가능 설치 가이드

이 프로젝트는 **다른 PC에서도 바로 실행 가능**하도록 자동 환경 감지 시스템을 포함하고 있습니다.

## 📋 시스템 요구사항

### 필수 설치 항목

1. **GCC (MinGW-w64)**
   - 다운로드: https://github.com/niXman/mingw-builds-binaries/releases
   - 설치 후 PATH에 추가하거나, `C:\mingw64\bin`에 설치

2. **MySQL 8.x**
   - 다운로드: https://dev.mysql.com/downloads/mysql/
   - 기본 설치 경로 또는 PATH에 추가

3. **Make 유틸리티**
   - MinGW 설치 시 `mingw32-make.exe` 포함됨

## 🚀 빠른 시작 (새로운 PC에서)

### 방법 1: 자동 설치 (권장)

```batch
# 1. 요구사항 확인
check_requirements.bat

# 2. 환경 자동 감지 (최초 1회만)
setup_env.bat

# 3. 서버 실행 (자동 빌드 포함)
run.bat
```

### 방법 2: 수동 설치

```batch
# 1. 환경 설정
setup_env.bat

# 2. 프로젝트 빌드
mingw32-make clean
mingw32-make

# 3. 서버 실행
run.bat
```

## 📁 생성되는 설정 파일

### `env.conf`
```ini
GCC_BIN=C:\mingw64\bin\
MYSQL_BIN=C:\Program Files\MySQL\MySQL Server 8.4\bin
MYSQL_INCLUDE=C:\Program Files\MySQL\MySQL Server 8.4\include
MYSQL_LIB=C:\Program Files\MySQL\MySQL Server 8.4\lib
MYSQL_DATA=C:\mysql_data
PROJECT_DIR=C:\Users\...\network02\
```

이 파일은 자동으로 생성되며, **각 PC의 환경에 맞게 경로가 자동 설정**됩니다.

## 🔧 작동 원리

### 1. `setup_env.bat` - 환경 감지
- 시스템에서 GCC, MySQL 자동 탐지
- `env.conf` 파일 생성 (PC별 설정)
- `env.conf.mk` 생성 (Makefile용)

### 2. `run.bat` - 실행
- `env.conf` 로드
- 경로 검증
- MySQL 서버 시작
- OTT 서버 실행 (필요시 자동 빌드)

### 3. `Makefile` - 빌드
- `env.conf.mk`에서 경로 로드
- 동적 컴파일 설정 적용

## 🎯 다른 PC로 이동 시

1. **프로젝트 폴더 전체 복사**
2. **새로운 PC에서:**
   ```batch
   # 요구사항 확인
   check_requirements.bat

   # 환경 감지 (자동)
   setup_env.bat

   # 실행
   run.bat
   ```

**중요:** `env.conf`와 `env.conf.mk`는 각 PC에서 자동 생성되므로 복사하지 마세요!

## 🐛 문제 해결

### "GCC not found" 에러
- MinGW-w64 설치 확인
- PATH 환경변수에 추가 또는
- `C:\mingw64\bin`에 설치

### "MySQL not found" 에러
- MySQL 8.x 설치 확인
- PATH에 추가 또는
- `C:\Program Files\MySQL\...` 경로 확인

### "env.conf not found" 에러
```batch
# 환경 재설정
setup_env.bat
```

### 빌드 에러
```batch
# 클린 빌드
mingw32-make clean
mingw32-make
```

## 📌 주요 파일 설명

| 파일 | 용도 | 버전 관리 |
|------|------|----------|
| `check_requirements.bat` | 시스템 요구사항 검사 | ✅ 커밋 |
| `setup_env.bat` | 환경 자동 감지 | ✅ 커밋 |
| `convert_env.bat` | env.conf → Makefile 변환 | ✅ 커밋 |
| `run.bat` | 서버 실행 | ✅ 커밋 |
| `env.conf` | PC별 환경 설정 | ❌ .gitignore |
| `env.conf.mk` | Makefile용 환경 설정 | ❌ .gitignore |
| `Makefile` | 빌드 설정 (동적) | ✅ 커밋 |

## 🔄 업데이트 방법

환경이 변경된 경우 (MySQL 재설치 등):

```batch
# 환경 재감지
setup_env.bat

# 재빌드
mingw32-make rebuild
```

## 💡 장점

- ✅ **완전 자동화**: 수동 경로 설정 불필요
- ✅ **이식성**: 다른 PC에서 즉시 실행 가능
- ✅ **오류 감지**: 누락된 의존성 자동 확인
- ✅ **유연성**: 다양한 설치 경로 지원
- ✅ **자동 빌드**: 실행 시 필요하면 자동 빌드

## 📞 지원

문제 발생 시:
1. `check_requirements.bat` 실행하여 요구사항 확인
2. `setup_env.bat` 재실행
3. 에러 메시지 확인

---

**이제 프로젝트를 다른 PC에 복사하고 `setup_env.bat`만 실행하면 됩니다! 🎉**
