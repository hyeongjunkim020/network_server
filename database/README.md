# Database Setup

## MySQL Database Schema

### Database 생성 및 초기화

```bash
# MySQL에 접속
mysql -u root -p

# 스키마 파일 실행
source schema.sql;
```

### 테이블 구조

#### users (사용자)
- `user_id`: 사용자 고유 ID (PK)
- `username`: 로그인 아이디
- `password`: 비밀번호 (실제 환경에서는 해시 필요)
- `email`: 이메일
- `created_at`: 계정 생성일
- `last_login`: 마지막 로그인 시간

#### videos (비디오)
- `video_id`: 비디오 고유 ID (PK)
- `title`: 비디오 제목
- `description`: 비디오 설명
- `file_path`: 비디오 파일 경로
- `thumbnail_path`: 썸네일 이미지 경로
- `duration`: 재생 시간 (초)
- `file_size`: 파일 크기 (바이트)
- `upload_date`: 업로드 날짜
- `view_count`: 조회수

#### watch_history (시청 이력)
- `history_id`: 이력 ID (PK)
- `user_id`: 사용자 ID (FK)
- `video_id`: 비디오 ID (FK)
- `position`: 재생 위치 (초)
- `watch_date`: 시청 날짜/시간

#### sessions (세션)
- `session_id`: 세션 ID (PK)
- `user_id`: 사용자 ID (FK)
- `created_at`: 생성 시간
- `expires_at`: 만료 시간

#### view_logs (조회 로그)
- `log_id`: 로그 ID (PK)
- `user_id`: 사용자 ID (FK, nullable)
- `video_id`: 비디오 ID (FK)
- `view_date`: 조회 날짜
- `ip_address`: 접속 IP