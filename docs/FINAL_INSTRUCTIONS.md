# 🎯 최종 사용 가이드

## ✅ 준비 완료!

프로젝트가 **완전히 이식 가능**하도록 구성되었습니다.

## 🚀 실행 방법 (현재 PC)

### 단 한 줄!

```batch
run.bat
```

**Windows 탐색기에서 `run.bat` 파일을 더블클릭하세요!**

## 📋 무엇이 자동으로 실행되나요?

1. ✅ **환경 자동 감지** (첫 실행 시)
   - GCC 경로 찾기
   - MySQL 경로 찾기
   - `env.conf` 자동 생성

2. ✅ **자동 빌드** (필요시)
   - `bin\ott_server.exe`가 없으면 자동 빌드

3. ✅ **MySQL 서버 시작**
   - 자동으로 MySQL 시작

4. ✅ **OTT 서버 시작**
   - `http://localhost:8080`에서 접속 가능

## 🔄 다른 PC에서 실행하기

### Step 1: 프로젝트 복사
```
USB 드라이브, 네트워크, 압축 파일 등으로 전체 폴더 복사
```

### Step 2: 새 PC에서 실행
```batch
run.bat
```

**끝!** 자동으로 새 PC의 환경을 감지하고 설정합니다.

## 📁 주요 파일

| 파일 | 설명 | 실행 |
|------|------|------|
| `run.bat` | ⭐ **메인 실행 파일** | **이것만 실행!** |
| `setup_env.bat` | 환경 감지 (자동 호출됨) | 선택적 |
| `check_requirements.bat` | 시스템 체크 | 선택적 |
| `env.conf` | PC별 설정 (자동 생성) | 편집 금지 |

## 🎮 실행 예시

### 첫 실행
```
> run.bat

Starting OTT Server...
Setting up environment...
[1/4] Checking for GCC...
   Found: C:\mingw64\bin\gcc.exe
[2/4] Checking for MySQL...
   Found: C:\Program Files\MySQL\MySQL Server 8.4
[3/4] Checking for MySQL data directory...
   Found: C:\mysql_data
[4/4] Setting project directory...
Converted env.conf to env.conf.mk

Starting MySQL...
Building server...
(빌드 중...)

Starting OTT Server...
Server running at http://localhost:8080
```

### 두 번째 실행 이후
```
> run.bat

Starting OTT Server...
Starting MySQL...
Starting OTT Server...
Server running at http://localhost:8080
```

## 🛠️ 문제 해결

### run.bat이 실행 안 됨
```batch
# 방법 1: PowerShell에서 실행
cd "프로젝트경로"
.\run.bat

# 방법 2: CMD에서 실행
cd "프로젝트경로"
run.bat
```

### "GCC not found" 에러
```
MinGW-w64를 설치하세요:
https://github.com/niXman/mingw-builds-binaries/releases
```

### "MySQL not found" 에러
```
MySQL 8.x를 설치하세요:
https://dev.mysql.com/downloads/mysql/
```

### 환경 재설정 필요시
```batch
del env.conf
del env.conf.mk
run.bat
```

## 💡 추가 정보

### 수동 빌드
```batch
mingw32-make clean
mingw32-make
```

### 서버만 시작 (빌드 스킵)
```batch
# bin\ott_server.exe가 이미 있으면 바로 시작됨
run.bat
```

### MySQL 데이터베이스 초기화
```batch
mysql -u root -p
source database/init.sql
```

## 📖 상세 문서

- **README.md** - 프로젝트 개요
- **QUICK_START.md** - 빠른 시작
- **SETUP_GUIDE.md** - 상세 설치 가이드
- **CHANGES.md** - 변경 사항

## ✨ 핵심 포인트

1. **`run.bat` 하나만 실행하면 됩니다**
2. **첫 실행 시 자동으로 환경 감지**
3. **다른 PC에 복사해도 자동으로 작동**
4. **수동 설정 필요 없음**

---

**이제 준비 완료! `run.bat`을 더블클릭하세요!** 🎉
