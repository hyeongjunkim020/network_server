# 동영상 대량 업로드 가이드

OTT 스트리밍 서버에 동영상을 업로드하는 방법을 안내합니다.

## 방법 1: 수동 업로드 (파일 복사)

### 단계:

1. **동영상 파일을 `public/videos` 폴더에 복사**
   ```
   public/videos/영화1.mp4
   public/videos/영화2.mp4
   public/videos/드라마1.mkv
   ```

2. **썸네일 이미지를 `public/thumbnails` 폴더에 복사 (선택사항)**
   ```
   public/thumbnails/영화1.jpg
   public/thumbnails/영화2.jpg
   ```

3. **자동 동기화 스크립트 실행**

   **Windows (Batch):**
   ```batch
   sync_videos.bat
   ```

   **Windows (PowerShell - 권장):**
   ```powershell
   powershell -ExecutionPolicy Bypass -File sync_videos.ps1
   ```

4. **서버 재시작** (선택사항)
   ```batch
   run.bat
   ```

## 방법 2: 웹 인터페이스 업로드 (진행 중)

### 단계:

1. **브라우저에서 업로드 페이지 접속**
   ```
   http://localhost:8080/upload.html
   ```

2. **파일 선택**
   - 드래그 앤 드롭으로 파일 추가
   - 또는 클릭하여 파일 선택

3. **업로드 시작**
   - "업로드 시작" 버튼 클릭
   - 진행 상황 확인

## sync_videos 스크립트 기능

### 자동으로 수행되는 작업:

1. ✅ `public/videos` 폴더 스캔
2. ✅ 지원 형식 확인 (MP4, AVI, MKV, MOV)
3. ✅ 데이터베이스에 자동 등록
4. ✅ 파일 크기 자동 계산
5. ✅ 썸네일 경로 자동 설정
6. ✅ 중복 방지 (ON DUPLICATE KEY UPDATE)

### 스크립트가 설정하는 정보:

- **Title**: 파일명 (확장자 제외)
- **Description**: "{파일명} - Video"
- **File Path**: `public/videos/{파일명}`
- **Thumbnail Path**: `public/thumbnails/{파일명}.jpg`
- **Duration**: 600초 (기본값, 수동 수정 필요)
- **File Size**: 실제 파일 크기

## 대량 업로드 Best Practices

### 1. 파일명 규칙

**좋은 예:**
```
public/videos/video1.mp4
public/videos/movie_action_2024.mp4
public/videos/drama_ep01.mkv
```

**피해야 할 예:**
```
public/videos/영화 제목 (2024) [1080p].mp4  # 공백, 특수문자
public/videos/한글제목.mp4  # 인코딩 문제 가능
```

### 2. 썸네일 생성

**자동 썸네일 생성 (ffmpeg 필요):**
```bash
ffmpeg -i video1.mp4 -ss 00:00:10 -vframes 1 public/thumbnails/video1.jpg
```

**PowerShell로 일괄 생성:**
```powershell
Get-ChildItem public\videos\*.mp4 | ForEach-Object {
    $name = $_.BaseName
    ffmpeg -i $_.FullName -ss 00:00:10 -vframes 1 "public\thumbnails\$name.jpg"
}
```

### 3. 파일 크기 최적화

**권장 사항:**
- 해상도: 1080p (1920x1080) 또는 720p (1280x720)
- 비트레이트: 3-5 Mbps (1080p), 1.5-3 Mbps (720p)
- 코덱: H.264 (비디오), AAC (오디오)

**ffmpeg로 최적화:**
```bash
ffmpeg -i input.mp4 -c:v libx264 -crf 23 -c:a aac -b:a 128k output.mp4
```

## 동영상 정보 수동 업데이트

데이터베이스에서 직접 정보를 수정할 수 있습니다:

```sql
-- 특정 비디오의 정보 수정
UPDATE videos
SET
    title = '새로운 제목',
    description = '새로운 설명',
    duration = 7200  -- 초 단위 (2시간)
WHERE video_id = 1;

-- 썸네일 경로 수정
UPDATE videos
SET thumbnail_path = 'public/thumbnails/custom_thumb.jpg'
WHERE video_id = 1;
```

## 실제 Duration 가져오기 (ffprobe)

### ffprobe 설치:
```
https://ffmpeg.org/download.html
```

### Duration 추출:
```bash
ffprobe -v error -show_entries format=duration -of default=noprint_wrappers=1:nokey=1 video.mp4
```

### PowerShell 스크립트로 자동 업데이트:
```powershell
Get-ChildItem public\videos\*.mp4 | ForEach-Object {
    $duration = & ffprobe -v error -show_entries format=duration -of default=noprint_wrappers=1:nokey=1 $_.FullName
    $duration = [math]::Floor($duration)
    $title = $_.BaseName

    & "$MYSQL_BIN\mysql.exe" -u root -e "USE ott_streaming; UPDATE videos SET duration=$duration WHERE title='$title';"
}
```

## 문제 해결

### 1. 동영상이 목록에 나타나지 않음
- `sync_videos.ps1` 다시 실행
- 데이터베이스 확인:
  ```sql
  SELECT * FROM videos;
  ```

### 2. 썸네일이 표시되지 않음
- 썸네일 파일이 `public/thumbnails/`에 있는지 확인
- 파일명이 일치하는지 확인

### 3. 동영상 재생이 안됨
- 파일 경로가 올바른지 확인
- 파일 형식이 브라우저에서 지원되는지 확인 (MP4 권장)

## 자동화 예시

### 1. 새 동영상 추가 후 자동 동기화

**watch_and_sync.ps1:**
```powershell
# 폴더 모니터링하여 새 파일 감지 시 자동 동기화
$watcher = New-Object System.IO.FileSystemWatcher
$watcher.Path = "public\videos"
$watcher.Filter = "*.mp4"
$watcher.EnableRaisingEvents = $true

Register-ObjectEvent $watcher "Created" -Action {
    Write-Host "New video detected, syncing..."
    & "sync_videos.ps1"
}

while ($true) { Start-Sleep 1 }
```

### 2. 예약 작업으로 자동 동기화

**Task Scheduler 설정:**
```
작업 스케줄러 열기
→ 기본 작업 만들기
→ 트리거: 매일 자정
→ 동작: powershell -ExecutionPolicy Bypass -File sync_videos.ps1
```

## 참고 링크

- FFmpeg: https://ffmpeg.org/
- MySQL Documentation: https://dev.mysql.com/doc/
- Video Encoding Guide: https://trac.ffmpeg.org/wiki/Encode/H.264
