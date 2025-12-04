-- OTT 스트리밍 서비스 SQLite 스키마
-- 초기 테이블 생성 스크립트

-- 사용자 테이블
CREATE TABLE IF NOT EXISTS users (
    user_id INTEGER PRIMARY KEY AUTOINCREMENT,
    username TEXT UNIQUE NOT NULL,
    password TEXT NOT NULL,
    email TEXT UNIQUE,
    is_admin INTEGER DEFAULT 0,
    created_at DATETIME DEFAULT CURRENT_TIMESTAMP
);

-- 비디오 테이블
CREATE TABLE IF NOT EXISTS videos (
    video_id INTEGER PRIMARY KEY AUTOINCREMENT,
    title TEXT NOT NULL,
    description TEXT,
    file_path TEXT NOT NULL,
    thumbnail_path TEXT,
    duration INTEGER,
    file_size INTEGER,
    view_count INTEGER DEFAULT 0,
    upload_date DATETIME DEFAULT CURRENT_TIMESTAMP
);

-- 시청 기록 테이블
CREATE TABLE IF NOT EXISTS watch_history (
    history_id INTEGER PRIMARY KEY AUTOINCREMENT,
    user_id INTEGER NOT NULL,
    video_id INTEGER NOT NULL,
    position INTEGER DEFAULT 0,
    last_watched DATETIME DEFAULT CURRENT_TIMESTAMP,
    FOREIGN KEY (user_id) REFERENCES users(user_id),
    FOREIGN KEY (video_id) REFERENCES videos(video_id),
    UNIQUE(user_id, video_id)
);

-- 세션 테이블
CREATE TABLE IF NOT EXISTS sessions (
    session_id TEXT PRIMARY KEY,
    user_id INTEGER NOT NULL,
    created_at DATETIME DEFAULT CURRENT_TIMESTAMP,
    expires_at DATETIME NOT NULL,
    FOREIGN KEY (user_id) REFERENCES users(user_id)
);

-- 조회 로그 테이블
CREATE TABLE IF NOT EXISTS view_logs (
    log_id INTEGER PRIMARY KEY AUTOINCREMENT,
    video_id INTEGER NOT NULL,
    user_id INTEGER,
    ip_address TEXT,
    view_date DATETIME DEFAULT CURRENT_TIMESTAMP,
    FOREIGN KEY (video_id) REFERENCES videos(video_id),
    FOREIGN KEY (user_id) REFERENCES users(user_id)
);

-- 인덱스 생성
CREATE INDEX IF NOT EXISTS idx_videos_title ON videos(title);
CREATE INDEX IF NOT EXISTS idx_videos_upload_date ON videos(upload_date);
CREATE INDEX IF NOT EXISTS idx_sessions_expires ON sessions(expires_at);
CREATE INDEX IF NOT EXISTS idx_watch_history_user ON watch_history(user_id);
CREATE INDEX IF NOT EXISTS idx_watch_history_video ON watch_history(video_id);

-- 초기 관리자 계정 생성 (bcrypt 해시 사용)
-- 기본 비밀번호: admin123 (프로덕션에서는 반드시 변경하세요!)
INSERT OR IGNORE INTO users (username, password, email, is_admin)
VALUES ('admin', '$2b$10$A3hBH9a3WQlUpr8t.k9GTOBkWHL39Eue2tULcg8RvaZg/0fkfFEmO', 'admin@example.com', 1);

-- 테스트 사용자 계정 생성 (bcrypt 해시 사용)
-- 기본 비밀번호: user123 (프로덕션에서는 반드시 변경하세요!)
INSERT OR IGNORE INTO users (username, password, email, is_admin)
VALUES ('user1', '$2b$10$H01SgL/B7aGfAIjTelwg0u73/5lkDZGEB10vdy1VSVB6Bu56GdtUm', 'user1@example.com', 0);