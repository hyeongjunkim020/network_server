-- Insert videos into database
USE ott_streaming;

-- Clear existing videos
DELETE FROM videos;
ALTER TABLE videos AUTO_INCREMENT = 1;

-- Insert video 1: 이딴게 챔프냐
INSERT INTO videos (title, description, file_path, thumbnail_path, duration, file_size)
VALUES (
    '이딴게 챔프냐',
    '이딴게 챔프냐 - 게임 컨텐츠 영상',
    'public/videos/video1.mp4',
    'public/thumbnails/video1.jpg',
    1049,
    402003013
);

-- Insert video 2: 장지환(괴물쥐)의 삶
INSERT INTO videos (title, description, file_path, thumbnail_path, duration, file_size)
VALUES (
    '장지환(괴물쥐)의 삶',
    '장지환(괴물쥐)의 삶 - 게임 컨텐츠 영상',
    'public/videos/video2.mp4',
    'public/thumbnails/video2.jpg',
    692,
    980544640
);

-- Verify insertion
SELECT video_id, title, file_path, thumbnail_path, duration FROM videos;
