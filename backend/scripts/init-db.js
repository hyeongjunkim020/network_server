/**
 * SQLite 데이터베이스 초기화 스크립트
 */

const Database = require('better-sqlite3');
const fs = require('fs');
const path = require('path');

// 데이터베이스 경로
const dbPath = path.join(__dirname, '../data/ott.db');
const dataDir = path.join(__dirname, '../data');
const videosDir = path.join(dataDir, 'videos');
const thumbnailsDir = path.join(dataDir, 'thumbnails');

// 디렉토리 생성
if (!fs.existsSync(dataDir)) {
    fs.mkdirSync(dataDir, { recursive: true });
    console.log('데이터 디렉토리 생성됨:', dataDir);
}

if (!fs.existsSync(videosDir)) {
    fs.mkdirSync(videosDir, { recursive: true });
    console.log('비디오 디렉토리 생성됨:', videosDir);
}

if (!fs.existsSync(thumbnailsDir)) {
    fs.mkdirSync(thumbnailsDir, { recursive: true });
    console.log('썸네일 디렉토리 생성됨:', thumbnailsDir);
}

// 데이터베이스 연결
const db = new Database(dbPath);
console.log('데이터베이스 연결됨:', dbPath);

// 테이블 생성
const createTables = () => {
    // 사용자 테이블
    db.exec(`
        CREATE TABLE IF NOT EXISTS users (
            user_id INTEGER PRIMARY KEY AUTOINCREMENT,
            username TEXT UNIQUE NOT NULL,
            password TEXT NOT NULL,
            email TEXT UNIQUE,
            is_admin INTEGER DEFAULT 0,
            created_at DATETIME DEFAULT CURRENT_TIMESTAMP
        )
    `);

    // 비디오 테이블
    db.exec(`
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
        )
    `);

    // 시청 기록 테이블
    db.exec(`
        CREATE TABLE IF NOT EXISTS watch_history (
            history_id INTEGER PRIMARY KEY AUTOINCREMENT,
            user_id INTEGER NOT NULL,
            video_id INTEGER NOT NULL,
            position INTEGER DEFAULT 0,
            last_watched DATETIME DEFAULT CURRENT_TIMESTAMP,
            FOREIGN KEY (user_id) REFERENCES users(user_id),
            FOREIGN KEY (video_id) REFERENCES videos(video_id),
            UNIQUE(user_id, video_id)
        )
    `);

    // 세션 테이블
    db.exec(`
        CREATE TABLE IF NOT EXISTS sessions (
            session_id TEXT PRIMARY KEY,
            user_id INTEGER NOT NULL,
            created_at DATETIME DEFAULT CURRENT_TIMESTAMP,
            expires_at DATETIME NOT NULL,
            FOREIGN KEY (user_id) REFERENCES users(user_id)
        )
    `);

    // 조회 로그 테이블
    db.exec(`
        CREATE TABLE IF NOT EXISTS view_logs (
            log_id INTEGER PRIMARY KEY AUTOINCREMENT,
            video_id INTEGER NOT NULL,
            user_id INTEGER,
            ip_address TEXT,
            view_date DATETIME DEFAULT CURRENT_TIMESTAMP,
            FOREIGN KEY (video_id) REFERENCES videos(video_id),
            FOREIGN KEY (user_id) REFERENCES users(user_id)
        )
    `);

    // 인덱스 생성
    db.exec('CREATE INDEX IF NOT EXISTS idx_videos_title ON videos(title)');
    db.exec('CREATE INDEX IF NOT EXISTS idx_videos_upload_date ON videos(upload_date)');
    db.exec('CREATE INDEX IF NOT EXISTS idx_sessions_expires ON sessions(expires_at)');

    console.log('테이블 생성 완료');
};

// 초기 데이터 삽입
const insertInitialData = () => {
    // 관리자 계정 확인
    const adminExists = db.prepare('SELECT COUNT(*) as count FROM users WHERE username = ?').get('admin');

    if (!adminExists.count) {
        // 관리자 계정 생성
        db.prepare(`
            INSERT INTO users (username, password, email, is_admin)
            VALUES (?, ?, ?, ?)
        `).run('admin', 'admin123', 'admin@example.com', 1);

        console.log('관리자 계정 생성됨: admin/admin123');
    }

    // 테스트 사용자 계정 확인
    const userExists = db.prepare('SELECT COUNT(*) as count FROM users WHERE username = ?').get('user1');

    if (!userExists.count) {
        // 일반 사용자 계정 생성
        db.prepare(`
            INSERT INTO users (username, password, email, is_admin)
            VALUES (?, ?, ?, ?)
        `).run('user1', 'user123', 'user1@example.com', 0);

        console.log('테스트 사용자 계정 생성됨: user1/user123');
    }

    // 샘플 비디오는 추가하지 않음 (실제 파일이 없으므로)
    console.log('샘플 비디오 생략 - 실제 비디오 업로드 필요');
};

// 실행
try {
    createTables();
    insertInitialData();
    console.log('\n✅ 데이터베이스 초기화 완료!');
    console.log('위치:', dbPath);
} catch (error) {
    console.error('❌ 데이터베이스 초기화 실패:', error);
    process.exit(1);
} finally {
    db.close();
}