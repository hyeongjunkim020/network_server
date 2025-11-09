-- 비디오 제목 업데이트 SQL
-- MySQL에서 실행하세요

USE ott_streaming;

-- 현재 비디오 목록 확인
SELECT video_id, title, file_path FROM videos;

-- 예시: YouTube 비디오 ID를 기반으로 제목 변경
-- video_id에 맞게 수정하세요

-- 예: youtube_F86UmwiiLGI → 원하는 제목
-- UPDATE videos SET title = '취손이들이랑 같다' WHERE video_id = 1;

-- 예: youtube_JAAKDmhq0k → 원하는 제목
-- UPDATE videos SET title = '라면' WHERE video_id = 2;

-- 모든 youtube_ 접두사 제거 (선택사항)
-- UPDATE videos SET title = REPLACE(title, 'youtube_', '') WHERE title LIKE 'youtube_%';

-- 업데이트 후 확인
SELECT video_id, title, file_path FROM videos;
