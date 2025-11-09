# YouTube 영상 다운로드 가이드

OTT 스트리밍 서버에 YouTube 영상을 다운로드하여 업로드하는 방법을 안내합니다.

## 📋 준비사항

이 기능은 `yt-dlp`를 사용하여 YouTube 영상을 다운로드합니다. 처음 실행 시 자동으로 다운로드됩니다.

## 🚀 사용 방법

### 방법 1: 웹 인터페이스 사용 (권장)

1. **브라우저에서 업로드 페이지 접속**
   ```
   http://localhost:8080/upload.html
   ```

2. **YouTube 링크 입력**
   - YouTube 링크 입력란에 영상 URL을 붙여넣기
   - 예: `https://www.youtube.com/watch?v=dQw4w9WgXcQ`

3. **다운로드 & 업로드 버튼 클릭**
   - PowerShell 명령어가 표시됩니다
   - "명령어 복사" 버튼 클릭

4. **PowerShell에서 명령어 실행**
   - Windows 검색에서 "PowerShell" 검색
   - 프로젝트 폴더로 이동:
     ```powershell
     cd "C:\Users\김형준\OneDrive - 호서대학교\바탕 화면\network02"
     ```
   - 복사한 명령어 붙여넣기 및 실행

5. **완료 후 새로고침**
   - 다운로드가 완료되면 브라우저에서 영상 목록 페이지 새로고침

### 방법 2: 직접 PowerShell 명령어 실행

PowerShell을 열고 프로젝트 폴더에서 다음 명령어를 실행:

```powershell
powershell -ExecutionPolicy Bypass -File youtube_downloader.ps1 -VideoUrl "https://www.youtube.com/watch?v=VIDEO_ID"
```

## 🎬 다운로드 프로세스

스크립트가 자동으로 다음 작업을 수행합니다:

1. ✅ **yt-dlp 확인/다운로드**
   - `yt-dlp.exe`가 없으면 자동으로 다운로드

2. ✅ **영상 정보 가져오기**
   - 제목, 길이, 비디오 ID 등 메타데이터 수집

3. ✅ **영상 다운로드**
   - 최대 1080p 화질로 다운로드
   - MP4 형식으로 자동 변환
   - `public/videos/` 폴더에 저장

4. ✅ **썸네일 다운로드**
   - YouTube 썸네일 자동 다운로드
   - JPG 형식으로 변환
   - `public/thumbnails/` 폴더에 저장

5. ✅ **데이터베이스 등록**
   - MySQL 데이터베이스에 자동 등록
   - 제목, 설명, 파일 경로, 썸네일 경로, 재생시간, 파일 크기 등 정보 저장

## ⚙ 다운로드 설정

스크립트는 다음 설정으로 영상을 다운로드합니다:

- **화질**: 최대 1080p (Full HD)
- **형식**: MP4 (H.264 + AAC)
- **병합**: 비디오 + 오디오 자동 병합
- **썸네일**: 자동 다운로드 및 JPG 변환

## 📊 다운로드 시간

영상 길이에 따라 다운로드 시간이 달라집니다:

| 영상 길이 | 예상 시간 |
|---------|---------|
| 3분 이하 | 1-3분 |
| 10분 이하 | 3-7분 |
| 30분 이하 | 10-15분 |
| 1시간 이상 | 20-30분 |

**참고**: 인터넷 속도와 YouTube 서버 상태에 따라 시간이 달라질 수 있습니다.

## 🛠 문제 해결

### 1. yt-dlp 다운로드 실패

**증상**: "yt-dlp 다운로드 실패" 오류

**해결책**:
- 인터넷 연결 확인
- 수동으로 다운로드:
  ```powershell
  Invoke-WebRequest -Uri "https://github.com/yt-dlp/yt-dlp/releases/latest/download/yt-dlp.exe" -OutFile "yt-dlp.exe"
  ```

### 2. 영상 정보를 가져올 수 없음

**증상**: "영상 정보를 가져올 수 없습니다" 오류

**해결책**:
- YouTube 링크가 올바른지 확인
- 영상이 비공개 또는 연령 제한이 있는지 확인
- yt-dlp 업데이트:
  ```powershell
  yt-dlp -U
  ```

### 3. 데이터베이스 등록 실패

**증상**: "데이터베이스 등록 실패" 오류

**해결책**:
- MySQL 서버가 실행 중인지 확인
- `env.conf` 파일의 `MYSQL_BIN` 경로 확인
- 수동으로 `sync_videos.ps1` 실행:
  ```powershell
  powershell -ExecutionPolicy Bypass -File sync_videos.ps1
  ```

## 📝 지원하는 플랫폼

`yt-dlp`는 YouTube 외에도 다양한 플랫폼을 지원합니다:

- YouTube
- Vimeo
- Dailymotion
- Twitch
- 그 외 1000+ 사이트

**참고**: 저작권이 있는 콘텐츠 다운로드 시 주의하세요.

## 🔒 법적 고지

- 이 도구는 교육 및 개인 사용 목적으로만 사용하세요
- 저작권이 있는 콘텐츠의 무단 다운로드 및 배포는 불법입니다
- YouTube 이용 약관을 준수하세요
- 다운로드한 콘텐츠의 재배포는 금지됩니다

## 💡 팁

1. **품질 선택**
   - 스크립트는 기본적으로 최대 1080p까지 다운로드
   - 더 높은 화질이 필요하면 스크립트 수정 가능

2. **자막 다운로드**
   - 현재는 자막을 다운로드하지 않음
   - 필요하면 `--write-sub` 옵션 추가

3. **재생목록 다운로드**
   - 개별 영상 URL만 지원
   - 재생목록은 각 영상을 개별적으로 다운로드해야 함

## 📖 참고 자료

- yt-dlp 공식 GitHub: https://github.com/yt-dlp/yt-dlp
- yt-dlp 문서: https://github.com/yt-dlp/yt-dlp#readme
- 지원 사이트 목록: https://github.com/yt-dlp/yt-dlp/blob/master/supportedsites.md
