/**
 * SQLite Database Setup Script
 * Simple database initialization using Node.js built-in sqlite module
 */

const sqlite3 = require('sqlite3').verbose();
const fs = require('fs');
const path = require('path');

// Database path - matching the .env configuration
const dbPath = path.join(__dirname, 'data', 'ott_streaming.db');
const dataDir = path.join(__dirname, 'data');

// Create data directory if not exists
if (!fs.existsSync(dataDir)) {
    fs.mkdirSync(dataDir, { recursive: true });
    console.log('✅ Data directory created:', dataDir);
}

// Create and initialize database
const db = new sqlite3.Database(dbPath, (err) => {
    if (err) {
        console.error('❌ Error opening database:', err);
        process.exit(1);
    }
    console.log('✅ Connected to SQLite database:', dbPath);
});

// Run SQL commands in sequence
db.serialize(() => {
    // Users table
    db.run(`
        CREATE TABLE IF NOT EXISTS users (
            user_id INTEGER PRIMARY KEY AUTOINCREMENT,
            username TEXT UNIQUE NOT NULL,
            password TEXT NOT NULL,
            email TEXT UNIQUE,
            is_admin INTEGER DEFAULT 0,
            created_at DATETIME DEFAULT CURRENT_TIMESTAMP
        )
    `, (err) => {
        if (err) console.error('Error creating users table:', err);
        else console.log('✅ Users table created');
    });

    // Videos table
    db.run(`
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
    `, (err) => {
        if (err) console.error('Error creating videos table:', err);
        else console.log('✅ Videos table created');
    });

    // Watch history table
    db.run(`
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
    `, (err) => {
        if (err) console.error('Error creating watch_history table:', err);
        else console.log('✅ Watch history table created');
    });

    // Sessions table
    db.run(`
        CREATE TABLE IF NOT EXISTS sessions (
            session_id TEXT PRIMARY KEY,
            user_id INTEGER NOT NULL,
            created_at DATETIME DEFAULT CURRENT_TIMESTAMP,
            expires_at DATETIME NOT NULL,
            FOREIGN KEY (user_id) REFERENCES users(user_id)
        )
    `, (err) => {
        if (err) console.error('Error creating sessions table:', err);
        else console.log('✅ Sessions table created');
    });

    // View logs table
    db.run(`
        CREATE TABLE IF NOT EXISTS view_logs (
            log_id INTEGER PRIMARY KEY AUTOINCREMENT,
            video_id INTEGER NOT NULL,
            user_id INTEGER,
            ip_address TEXT,
            view_date DATETIME DEFAULT CURRENT_TIMESTAMP,
            FOREIGN KEY (video_id) REFERENCES videos(video_id),
            FOREIGN KEY (user_id) REFERENCES users(user_id)
        )
    `, (err) => {
        if (err) console.error('Error creating view_logs table:', err);
        else console.log('✅ View logs table created');
    });

    // Create indexes
    db.run('CREATE INDEX IF NOT EXISTS idx_videos_title ON videos(title)');
    db.run('CREATE INDEX IF NOT EXISTS idx_videos_upload_date ON videos(upload_date)');
    db.run('CREATE INDEX IF NOT EXISTS idx_sessions_expires ON sessions(expires_at)');
    db.run('CREATE INDEX IF NOT EXISTS idx_watch_history_user ON watch_history(user_id)');
    db.run('CREATE INDEX IF NOT EXISTS idx_watch_history_video ON watch_history(video_id)');

    // Insert initial admin account (password should be hashed in production)
    db.run(`
        INSERT OR IGNORE INTO users (username, password, email, is_admin)
        VALUES ('admin', 'admin123', 'admin@example.com', 1)
    `, (err) => {
        if (!err) console.log('✅ Admin account created: admin/admin123');
    });

    // Insert test user account
    db.run(`
        INSERT OR IGNORE INTO users (username, password, email, is_admin)
        VALUES ('user1', 'user123', 'user1@example.com', 0)
    `, (err) => {
        if (!err) console.log('✅ Test user created: user1/user123');
    });
});

// Close database connection
db.close((err) => {
    if (err) {
        console.error('❌ Error closing database:', err);
    } else {
        console.log('\n🎉 Database setup complete!');
        console.log('📍 Location:', dbPath);
        console.log('👤 Default accounts:');
        console.log('   Admin: admin/admin123');
        console.log('   User: user1/user123');
    }
});