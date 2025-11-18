#!/usr/bin/env python3
# -*- coding: utf-8 -*-

import sqlite3
import os

# DB path
db_path = r'c:\network_server\data\ott_streaming.db'

# Connect
conn = sqlite3.connect(db_path)
cursor = conn.cursor()

# Get videos
cursor.execute("SELECT video_id, file_path FROM videos")
videos = cursor.fetchall()

print(f"Found {len(videos)} videos in database")

for video_id, file_path in videos:
    # Extract filename
    filename = os.path.basename(file_path)
    # Remove extension
    base_name = os.path.splitext(filename)[0]

    # Generate thumbnail path
    thumbnail_path = f"public/thumbnails/{base_name}.jpg"

    # Check if thumbnail file exists
    actual_thumb_path = rf"c:\network_server\{thumbnail_path.replace('/', chr(92))}"

    if os.path.exists(actual_thumb_path):
        # Update DB
        cursor.execute(
            "UPDATE videos SET thumbnail_path = ? WHERE video_id = ?",
            (thumbnail_path, video_id)
        )
        print(f"[OK] Updated video_id={video_id}: {thumbnail_path}")
    else:
        print(f"[ERROR] Thumbnail not found for video_id={video_id}: {thumbnail_path}")

# Commit changes
conn.commit()

# Check results
cursor.execute("SELECT video_id, thumbnail_path, duration FROM videos")
results = cursor.fetchall()

print("\n=== Updated Database ===")
for row in results:
    print(f"ID {row[0]}: thumbnail={row[1]}, duration={row[2]:.1f}s")

conn.close()
print("\n[SUCCESS] Database updated successfully!")
