# OTT 스트리밍 서버 접속 방법

## 1. 서버 시작하기

### 방법 1: run.bat 더블클릭 (가장 간단!)
```
C:\network02\run.bat 더블클릭
```

### 방법 2: 명령 프롬프트에서 실행
```batch
cd C:\network02
run.bat
```

## 2. 서버 상태 확인

서버가 정상적으로 시작되면 다음 메시지가 표시됩니다:
```
======================================
OTT Streaming Server
======================================

Starting MySQL Server...
Waiting for MySQL to be ready...

Starting OTT Server...
Server will be available at http://localhost:8080

Server is listening on port 8080
```

## 3. 웹 브라우저로 접속하기

### 로컬 접속 (같은 컴퓨터에서)
```
http://localhost:8080
```

또는

```
http://127.0.0.1:8080
```

### 다른 컴퓨터에서 접속 (같은 네트워크)

1. **서버 컴퓨터의 IP 주소 확인**
   - Windows 키 + R → cmd 입력
   - `ipconfig` 입력
   - IPv4 주소 확인 (예: 192.168.0.100)

2. **클라이언트 컴퓨터의 브라우저에서 접속**
   ```
   http://192.168.0.100:8080
   ```

## 4. 로그인하기

### 기본 계정 (테스트용)

**관리자 계정:**
- Username: `admin`
- Password: `admin123`

**일반 사용자 계정:**
- Username: `user1`
- Password: `pass123`

또는

- Username: `user2`
- Password: `pass123`

## 5. 페이지 구조

### 메인 페이지 (/)
- `http://localhost:8080/` 또는 `http://localhost:8080/index.html`
- 로그인 페이지

### 비디오 목록 페이지
- 로그인 후 자동으로 이동
- 업로드된 모든 비디오 표시
- 썸네일 클릭하여 재생

### 비디오 재생 페이지
- 비디오 플레이어
- 재생 위치 자동 저장
- 이어보기 기능

## 6. API 엔드포인트

### 로그인
```
POST http://localhost:8080/api/login
Body: {"username":"admin","password":"admin123"}
```

### 비디오 목록 조회
```
GET http://localhost:8080/api/videos
```

### 특정 비디오 정보
```
GET http://localhost:8080/api/video/1
```

### 시청 이력 저장
```
POST http://localhost:8080/api/watch-history
Body: {"userId":"1","videoId":"1","position":"120"}
```

### 비디오 업로드
```
POST http://localhost:8080/api/upload
Body: {"title":"Video Title","description":"Description","filePath":"../public/videos/video.mp4","duration":600}
```

## 7. 문제 해결

### "연결할 수 없음" 오류
- 서버가 실행 중인지 확인
- 방화벽 설정 확인 (8080 포트 허용 필요)
- MySQL 서버가 실행 중인지 확인

### 비디오가 재생되지 않음
- 비디오 파일이 `public/videos/` 폴더에 있는지 확인
- 비디오 형식이 MP4인지 확인
- 브라우저 콘솔(F12)에서 오류 확인

### 썸네일이 표시되지 않음
- 썸네일 파일이 `public/thumbnails/` 폴더에 있는지 확인
- JPG 형식인지 확인

## 8. 서버 종료하기

### 방법 1: 서버 창에서
- 서버가 실행 중인 명령 프롬프트 창에서 `Ctrl + C` 누르기

### 방법 2: 작업 관리자
- Ctrl + Shift + Esc
- "ott_server.exe" 프로세스 찾기
- 프로세스 종료

### 방법 3: MySQL 서버도 함께 종료
- 작업 관리자에서 "mysqld.exe"도 종료

## 9. 비디오 추가하기

### 로컬 비디오 파일
```batch
cd C:\network02
add_video.bat "C:\경로\내비디오.mp4" "제목" "설명"
```

### 유튜브 영상
```batch
cd C:\network02
add_youtube_easy.bat
```
그 다음 URL, 제목, 설명 입력

## 10. 추천 브라우저

✅ Google Chrome (권장)
✅ Microsoft Edge
✅ Mozilla Firefox
⚠️ Safari (일부 기능 제한)
❌ Internet Explorer (지원 안 함)

---

**즐거운 스트리밍 되세요! 🎬**
