/**
 * Migrate plaintext passwords to bcrypt hashes
 * Run this after initial database setup
 */

const sqlite3 = require('sqlite3').verbose();
const bcrypt = require('bcryptjs');
const path = require('path');

const BCRYPT_ROUNDS = 10;
const dbPath = path.join(__dirname, 'data', 'ott_streaming.db');

// Helper function to hash password
async function hashPassword(password) {
    return await bcrypt.hash(password, BCRYPT_ROUNDS);
}

// Open database
const db = new sqlite3.Database(dbPath, (err) => {
    if (err) {
        console.error('❌ Error opening database:', err);
        process.exit(1);
    }
    console.log('✅ Connected to database');
});

// Migrate passwords
async function migratePasswords() {
    // Get all users
    db.all('SELECT user_id, username, password FROM users', async (err, users) => {
        if (err) {
            console.error('❌ Error reading users:', err);
            db.close();
            return;
        }

        console.log(`Found ${users.length} users to check`);

        for (const user of users) {
            // Check if already hashed (bcrypt hashes start with $2)
            if (user.password && !user.password.startsWith('$2')) {
                console.log(`🔄 Migrating password for user: ${user.username}`);

                const hashedPassword = await hashPassword(user.password);

                // Update password in database
                db.run(
                    'UPDATE users SET password = ? WHERE user_id = ?',
                    [hashedPassword, user.user_id],
                    (err) => {
                        if (err) {
                            console.error(`❌ Error updating password for ${user.username}:`, err);
                        } else {
                            console.log(`✅ Password migrated for ${user.username}`);
                        }
                    }
                );
            } else {
                console.log(`✓ ${user.username} already has hashed password`);
            }
        }

        // Close database after a delay to ensure all updates complete
        setTimeout(() => {
            db.close((err) => {
                if (err) {
                    console.error('Error closing database:', err);
                } else {
                    console.log('\n🎉 Password migration complete!');
                    console.log('All passwords are now bcrypt hashed.');
                }
            });
        }, 2000);
    });
}

// Install bcryptjs if not present
const { exec } = require('child_process');
exec('npm list bcryptjs', (err) => {
    if (err) {
        console.log('📦 Installing bcryptjs...');
        exec('npm install bcryptjs', (err) => {
            if (err) {
                console.error('❌ Failed to install bcryptjs:', err);
                process.exit(1);
            }
            console.log('✅ bcryptjs installed');
            migratePasswords();
        });
    } else {
        migratePasswords();
    }
});