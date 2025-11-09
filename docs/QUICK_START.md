# 🚀 빠른 시작 가이드

## 원클릭 실행

```batch
run.bat
```

**그게 전부입니다!** 🎉

## 무슨 일이 일어나나요?

`run.bat`을 실행하면 자동으로:

1. ✅ **시스템 요구사항 체크** (GCC, MySQL)
2. ✅ **환경 자동 감지** (처음 실행 시)
3. ✅ **프로젝트 빌드** (필요한 경우)
4. ✅ **MySQL 서버 시작**
5. ✅ **OTT 서버 시작**

## 실행 흐름

### 첫 실행 (새로운 PC)
```
> run.bat

======================================
OTT Streaming Server
======================================

Environment not configured. Setting up automatically...

[1/2] Checking system requirements...
[2/2] Detecting environment...
[OK] Environment configured successfully!

[OK] Environment ready
     GCC: C:\mingw64\bin
     MySQL: C:\Program Files\MySQL\MySQL Server 8.4\bin

[!] Server not built yet. Building now...
(빌드 진행...)
[OK] Build complete!

======================================
Starting Services
======================================

[1/2] Starting MySQL Server...
[OK] MySQL started
[2/2] Starting OTT Server...
       Server URL: http://localhost:8080
       Press Ctrl+C to stop

Server running...
```

### 두 번째 실행 이후
```
> run.bat

======================================
OTT Streaming Server
======================================

[OK] Environment ready
     GCC: C:\mingw64\bin
     MySQL: C:\Program Files\MySQL\MySQL Server 8.4\bin

======================================
Starting Services
======================================

[1/2] Starting MySQL Server...
[OK] MySQL started
[2/2] Starting OTT Server...
       Server URL: http://localhost:8080
       Press Ctrl+C to stop

Server running...
```

## 필수 요구사항

### 설치 필요
- **MinGW-w64**: https://github.com/niXman/mingw-builds-binaries/releases
- **MySQL 8.x**: https://dev.mysql.com/downloads/mysql/

### 자동 처리
- 경로 감지 ✅
- 환경 설정 ✅
- 빌드 시스템 ✅

## 문제 해결

### "GCC not found" 에러
```batch
# MinGW가 설치되지 않음
# 해결: MinGW-w64 설치
```

### "MySQL not found" 에러
```batch
# MySQL이 설치되지 않음
# 해결: MySQL 8.x 설치
```

### 환경이 바뀐 경우 (MySQL 재설치 등)
```batch
# env.conf 삭제하고 재실행
del env.conf
run.bat
```

## 다른 PC로 이동

1. 프로젝트 폴더 전체 복사
2. 새 PC에서 `run.bat` 실행
3. 끝!

---

**더 이상 복잡한 설정은 필요 없습니다.** `run.bat` 하나면 충분합니다! 🎯
