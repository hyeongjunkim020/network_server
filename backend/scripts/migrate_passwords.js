// Password Migration Script
// Migrates plaintext passwords to bcrypt hashes

const sqlite3 = require('sqlite3').verbose();
const bcrypt = require('bcryptjs');
const path = require('path');

const DB_PATH = path.join(__dirname, '../../data/ott_streaming.db');
const BCRYPT_ROUNDS = 10;

async function hashPassword(password) {
    return await bcrypt.hash(password, BCRYPT_ROUNDS);
}

async function migratePasswords() {
    const db = new sqlite3.Database(DB_PATH);

    console.log('Starting password migration...');

    // Get all users
    db.all('SELECT user_id, username, password FROM users', async (err, rows) => {
        if (err) {
            console.error('Error reading users:', err);
            db.close();
            return;
        }

        for (const user of rows) {
            // Check if already hashed (bcrypt hashes start with $2)
            if (user.password && !user.password.startsWith('$2')) {
                console.log(`Migrating password for user: ${user.username}`);

                // Hash the password
                const hashedPassword = await hashPassword(user.password);

                // Update in database
                db.run(
                    'UPDATE users SET password = ? WHERE user_id = ?',
                    [hashedPassword, user.user_id],
                    (err) => {
                        if (err) {
                            console.error(`Error updating user ${user.username}:`, err);
                        } else {
                            console.log(`✓ Password migrated for ${user.username}`);
                        }
                    }
                );
            } else {
                console.log(`⚠ User ${user.username} already has hashed password`);
            }
        }

        // Special handling for admin account
        const defaultAdminHash = await hashPassword('admin123');
        db.run(
            'UPDATE users SET password = ? WHERE username = ? AND password = ?',
            [defaultAdminHash, 'admin', 'admin123'],
            (err) => {
                if (err) {
                    console.error('Error updating admin password:', err);
                } else {
                    console.log('✓ Admin password updated');
                }

                console.log('Migration complete!');
                db.close();
            }
        );
    });
}

// Run migration
migratePasswords().catch(console.error);