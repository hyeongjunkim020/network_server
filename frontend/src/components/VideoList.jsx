// 비디오 목록 컴포넌트
import { useState, useEffect } from 'react';
import { useNavigate } from 'react-router-dom';
import { videoAPI, watchHistoryAPI } from '../services/api';
import { logout, getCurrentUser, isAdmin as checkIsAdmin } from '../services/auth';

const VideoList = () => {
  const navigate = useNavigate();
  const [videos, setVideos] = useState([]);
  const [watchHistory, setWatchHistory] = useState([]);
  const [continueWatching, setContinueWatching] = useState([]);
  const [loading, setLoading] = useState(true);
  const [error, setError] = useState('');
  const [scrolled, setScrolled] = useState(false);

  const currentUser = getCurrentUser();
  const isAdmin = checkIsAdmin();

  // 컴포넌트 마운트 시 비디오 목록 로드
  useEffect(() => {
    loadVideos();

    // 스크롤 이벤트 리스너
    const handleScroll = () => {
      setScrolled(window.scrollY > 50);
    };

    window.addEventListener('scroll', handleScroll);
    return () => window.removeEventListener('scroll', handleScroll);
  }, []);

  // 비디오 목록 로드
  const loadVideos = async () => {
    try {
      setLoading(true);

      // 비디오 목록과 시청 이력 병렬 로드
      const [videosResponse, historyResponse] = await Promise.all([
        videoAPI.getVideos(),
        watchHistoryAPI.getHistory(currentUser.userId),
      ]);

      if (videosResponse.data.success) {
        setVideos(videosResponse.data.videos);

        // 시청 이력 설정
        const history = historyResponse.data.history || [];
        setWatchHistory(history);

        // 이어보기 목록 생성 (1% ~ 95% 시청)
        const incomplete = videosResponse.data.videos
          .filter((video) => {
            const watchData = history.find((h) => h.video_id === video.id);
            if (!watchData || !video.duration) return false;

            const progressPercent = (watchData.watch_position / video.duration) * 100;
            return progressPercent > 1 && progressPercent < 95;
          })
          .sort((a, b) => {
            const watchA = history.find((h) => h.video_id === a.id);
            const watchB = history.find((h) => h.video_id === b.id);
            return new Date(watchB.watch_date) - new Date(watchA.watch_date);
          });

        setContinueWatching(incomplete);
      }

      setLoading(false);
    } catch (err) {
      console.error('Error loading videos:', err);
      setError('Unable to connect to server');
      setLoading(false);
    }
  };

  // 비디오 재생
  const playVideo = (videoId) => {
    navigate(`/player/${videoId}`);
  };

  // 비디오 이름 변경
  const renameVideo = async (videoId, currentTitle) => {
    const newTitle = prompt('새로운 제목을 입력하세요:', currentTitle);

    if (!newTitle || newTitle === currentTitle) return;

    try {
      const response = await videoAPI.renameVideo(videoId, newTitle);

      if (response.data.success) {
        alert('영상 제목이 성공적으로 변경되었습니다.');
        loadVideos();
      } else {
        alert('제목 변경에 실패했습니다: ' + (response.data.message || '알 수 없는 오류'));
      }
    } catch (err) {
      console.error('Error renaming video:', err);
      alert('서버와 연결할 수 없습니다.');
    }
  };

  // 비디오 삭제
  const deleteVideo = async (videoId, videoTitle) => {
    if (!confirm(`정말로 "${videoTitle}" 영상을 삭제하시겠습니까?\n\n이 작업은 되돌릴 수 없으며, 파일과 데이터베이스에서 완전히 제거됩니다.`)) {
      return;
    }

    try {
      const response = await videoAPI.deleteVideo(videoId);

      if (response.data.success) {
        alert('영상이 성공적으로 삭제되었습니다.');
        loadVideos();
      } else {
        alert('영상 삭제에 실패했습니다: ' + (response.data.message || '알 수 없는 오류'));
      }
    } catch (err) {
      console.error('Error deleting video:', err);
      alert('서버와 연결할 수 없습니다.');
    }
  };

  // 비디오 카드 생성
  const VideoCard = ({ video, showContinueWatching = false }) => {
    const watchData = watchHistory.find((h) => h.video_id === video.id);
    const progressPercent = watchData && video.duration > 0
      ? (watchData.watch_position / video.duration) * 100
      : 0;

    const remainingTime = watchData && video.duration > 0
      ? formatDuration(video.duration - watchData.watch_position)
      : '';

    const thumbnailPath = video.thumbnail_path || `public/thumbnails/${video.title}.jpg`;

    return (
      <div className="video-card" onClick={() => playVideo(video.id)}>
        <div className="video-thumbnail">
          <img
            src={`http://localhost:8080/${thumbnailPath}`}
            alt={video.title}
            onError={(e) => {
              e.target.onerror = null;
              e.target.src = "data:image/svg+xml,%3Csvg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 300 169'%3E%3Crect fill='%232F2F2F' width='300' height='169'/%3E%3Ctext fill='%23808080' x='50%25' y='50%25' dominant-baseline='middle' text-anchor='middle' font-family='Arial' font-size='48'%3E▶%3C/text%3E%3C/svg%3E";
            }}
          />

          {progressPercent > 0 && (
            <div className="video-progress-bar">
              <div
                className="video-progress-fill"
                style={{ width: `${progressPercent}%` }}
              />
            </div>
          )}

          {showContinueWatching && progressPercent > 0 && (
            <div className="continue-watching-badge">
              <svg width="16" height="16" viewBox="0 0 16 16" fill="white">
                <path d="M8 2a6 6 0 1 1 0 12A6 6 0 0 1 8 2zm0 1a5 5 0 1 0 0 10A5 5 0 0 0 8 3zm-.5 7.5l4-3-4-3v6z"/>
              </svg>
              이어보기
            </div>
          )}

          <div className="video-duration-badge">
            {formatDuration(video.duration)}
          </div>
        </div>

        <div className="video-card-content">
          <h3>{video.title}</h3>
          <p>{video.description || 'No description available'}</p>

          {showContinueWatching && progressPercent > 0 && (
            <div className="progress-info">
              {Math.floor(progressPercent)}% 시청 · {remainingTime} 남음
            </div>
          )}
        </div>

        {isAdmin && (
          <>
            <button
              className="rename-video-btn"
              onClick={(e) => {
                e.stopPropagation();
                renameVideo(video.id, video.title);
              }}
              title="Rename video"
            >
              ✏️
            </button>
            <button
              className="delete-video-btn"
              onClick={(e) => {
                e.stopPropagation();
                deleteVideo(video.id, video.title);
              }}
              title="Delete video"
            >
              ×
            </button>
          </>
        )}
      </div>
    );
  };

  // 시간 포맷 (초 -> MM:SS 또는 HH:MM:SS)
  const formatDuration = (seconds) => {
    const hours = Math.floor(seconds / 3600);
    const minutes = Math.floor((seconds % 3600) / 60);
    const secs = seconds % 60;

    if (hours > 0) {
      return `${hours}:${String(minutes).padStart(2, '0')}:${String(secs).padStart(2, '0')}`;
    }
    return `${minutes}:${String(secs).padStart(2, '0')}`;
  };

  return (
    <>
      <nav className={`navbar ${scrolled ? 'scrolled' : ''}`}>
        <div className="nav-container">
          <h1>OTT Streaming</h1>
          <div className="nav-user">
            <span>{currentUser.username}</span>
            {isAdmin && (
              <button
                onClick={() => navigate('/upload')}
                className="btn-primary"
              >
                ⬆️ Upload
              </button>
            )}
            <button onClick={logout} className="btn-secondary">
              Logout
            </button>
          </div>
        </div>
      </nav>

      <div className="container">
        {/* 이어보기 섹션 */}
        {continueWatching.length > 0 && (
          <section className="video-section">
            <h2 className="section-title">이어보기</h2>
            <div className="video-grid">
              {continueWatching.map((video) => (
                <VideoCard
                  key={video.id}
                  video={video}
                  showContinueWatching={true}
                />
              ))}
            </div>
          </section>
        )}

        {/* 전체 영상 섹션 */}
        <section className="video-section">
          <h2 className="section-title">전체 영상</h2>
          <div className="video-grid">
            {videos.map((video) => (
              <VideoCard key={video.id} video={video} />
            ))}
          </div>
        </section>

        {loading && <div className="loading">Loading videos...</div>}

        {error && <div className="error-message show">{error}</div>}
      </div>
    </>
  );
};

export default VideoList;
