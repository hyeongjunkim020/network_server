// 비디오 플레이어 컴포넌트
import { useState, useEffect, useRef } from 'react';
import { useParams, useNavigate } from 'react-router-dom';
import { videoAPI, watchHistoryAPI, recommendationAPI } from '../services/api';
import { logout, getCurrentUser } from '../services/auth';

const VideoPlayer = () => {
  const { id } = useParams();
  const navigate = useNavigate();
  const videoRef = useRef(null);
  const saveIntervalRef = useRef(null);

  const [video, setVideo] = useState(null);
  const [allVideos, setAllVideos] = useState([]);
  const [recommendations, setRecommendations] = useState([]);
  const [savedPosition, setSavedPosition] = useState(0);
  const [showResumeDialog, setShowResumeDialog] = useState(false);
  const [loading, setLoading] = useState(true);

  const currentUser = getCurrentUser();

  // 컴포넌트 마운트 시 비디오 로드
  useEffect(() => {
    if (id) {
      loadVideo();
      loadAllEpisodes();
    }

    return () => {
      // 컴포넌트 언마운트 시 시청 위치 저장 및 인터벌 정리
      if (videoRef.current && !videoRef.current.paused) {
        saveWatchPosition(Math.floor(videoRef.current.currentTime));
      }
      if (saveIntervalRef.current) {
        clearInterval(saveIntervalRef.current);
      }
    };
  }, [id]);

  // 비디오 정보 로드
  const loadVideo = async () => {
    try {
      const response = await videoAPI.getVideo(id);

      if (response.data.success) {
        setVideo(response.data.video);

        // 저장된 시청 위치가 있으면 다이얼로그 표시
        if (response.data.watchPosition > 0) {
          setSavedPosition(response.data.watchPosition);
          setShowResumeDialog(true);
        } else {
          startFromBeginning();
        }
      }

      setLoading(false);
    } catch (err) {
      console.error('Error loading video:', err);
      setLoading(false);
    }
  };

  // 전체 에피소드 로드
  const loadAllEpisodes = async () => {
    try {
      const response = await videoAPI.getVideos();
      if (response.data.success) {
        setAllVideos(response.data.videos);
      }
    } catch (err) {
      console.error('Error loading episodes:', err);
    }
  };

  // 추천 영상 로드
  const loadRecommendations = async () => {
    try {
      const response = await recommendationAPI.getRecommendations(currentUser.userId);
      if (response.data.success && response.data.recommendations.length > 0) {
        setRecommendations(response.data.recommendations);
      }
    } catch (err) {
      console.error('Error loading recommendations:', err);
    }
  };

  // 이어보기
  const resumeVideo = () => {
    setShowResumeDialog(false);
    if (videoRef.current) {
      videoRef.current.currentTime = savedPosition;
      videoRef.current.play();
    }
    setupVideoTracking();
  };

  // 처음부터 보기
  const startFromBeginning = () => {
    setShowResumeDialog(false);
    if (videoRef.current) {
      videoRef.current.currentTime = 0;
      videoRef.current.play();
    }
    setupVideoTracking();
  };

  // 비디오 트래킹 설정
  const setupVideoTracking = () => {
    // 10초마다 시청 위치 저장
    saveIntervalRef.current = setInterval(() => {
      if (videoRef.current && !videoRef.current.paused) {
        saveWatchPosition(Math.floor(videoRef.current.currentTime));
      }
    }, 10000);

    // 비디오 종료 시 추천 영상 로드
    if (videoRef.current) {
      videoRef.current.addEventListener('ended', () => {
        saveWatchPosition(Math.floor(videoRef.current.currentTime));
        loadRecommendations();
      });
    }
  };

  // 시청 위치 저장
  const saveWatchPosition = async (position) => {
    try {
      await watchHistoryAPI.savePosition(currentUser.userId, id, position);
    } catch (err) {
      console.error('Error saving watch position:', err);
    }
  };

  // 특정 시간으로 이동
  const jumpToTime = () => {
    const hours = parseInt(document.getElementById('jumpHours').value) || 0;
    const minutes = parseInt(document.getElementById('jumpMinutes').value) || 0;
    const seconds = parseInt(document.getElementById('jumpSeconds').value) || 0;

    const totalSeconds = hours * 3600 + minutes * 60 + seconds;

    if (videoRef.current && totalSeconds <= videoRef.current.duration) {
      videoRef.current.currentTime = totalSeconds;
      saveWatchPosition(totalSeconds);
    } else {
      alert('입력한 시간이 영상 길이를 초과합니다.');
    }
  };

  // 건너뛰기 (앞/뒤로 이동)
  const skipTime = (seconds) => {
    if (videoRef.current) {
      const newTime = videoRef.current.currentTime + seconds;
      if (newTime >= 0 && newTime <= videoRef.current.duration) {
        videoRef.current.currentTime = newTime;
        saveWatchPosition(Math.floor(newTime));
        showSkipIndicator(seconds > 0 ? `⏩ ${seconds}초 앞으로` : `⏪ ${Math.abs(seconds)}초 뒤로`);
      }
    }
  };

  // 건너뛰기 인디케이터 표시
  const showSkipIndicator = (text) => {
    const existing = document.querySelector('.skip-indicator');
    if (existing) existing.remove();

    const indicator = document.createElement('div');
    indicator.className = 'skip-indicator';
    indicator.textContent = text;
    indicator.style.cssText = `
      position: fixed;
      top: 50%;
      left: 50%;
      transform: translate(-50%, -50%);
      background: rgba(0, 0, 0, 0.8);
      color: white;
      padding: 20px 40px;
      border-radius: 10px;
      font-size: 1.5rem;
      z-index: 9999;
      pointer-events: none;
      animation: fadeInOut 0.8s ease-in-out;
    `;

    document.body.appendChild(indicator);
    setTimeout(() => indicator.remove(), 800);
  };

  // 키보드 단축키
  useEffect(() => {
    const handleKeyDown = (event) => {
      if (!videoRef.current) return;

      switch (event.key) {
        case 'ArrowLeft':
          event.preventDefault();
          skipTime(-10);
          break;
        case 'ArrowRight':
          event.preventDefault();
          skipTime(10);
          break;
        case ' ':
        case 'k':
          event.preventDefault();
          if (videoRef.current.paused) {
            videoRef.current.play();
            showSkipIndicator('▶ 재생');
          } else {
            videoRef.current.pause();
            showSkipIndicator('⏸ 일시정지');
          }
          break;
        case 'f':
          event.preventDefault();
          if (document.fullscreenElement) {
            document.exitFullscreen();
          } else {
            videoRef.current.requestFullscreen();
          }
          break;
        case 'm':
          event.preventDefault();
          videoRef.current.muted = !videoRef.current.muted;
          showSkipIndicator(videoRef.current.muted ? '🔇 음소거' : '🔊 음소거 해제');
          break;
        default:
          break;
      }
    };

    document.addEventListener('keydown', handleKeyDown);
    return () => document.removeEventListener('keydown', handleKeyDown);
  }, []);

  // 시간 포맷
  const formatTime = (seconds) => {
    const hours = Math.floor(seconds / 3600);
    const minutes = Math.floor((seconds % 3600) / 60);
    const secs = Math.floor(seconds % 60);

    if (hours > 0) {
      return `${hours}:${String(minutes).padStart(2, '0')}:${String(secs).padStart(2, '0')}`;
    }
    return `${minutes}:${String(secs).padStart(2, '0')}`;
  };

  const formatDuration = (seconds) => {
    const hours = Math.floor(seconds / 3600);
    const minutes = Math.floor((seconds % 3600) / 60);
    const secs = seconds % 60;

    if (hours > 0) {
      return `${hours}h ${minutes}m ${secs}s`;
    }
    return `${minutes}m ${secs}s`;
  };

  if (loading) {
    return <div className="loading">Loading video...</div>;
  }

  if (!video) {
    return <div className="error-message show">비디오를 찾을 수 없습니다.</div>;
  }

  const videoPath = video.file_path || `public/videos/${video.title}.mp4`;

  return (
    <>
      <style>{`
        @keyframes fadeInOut {
          0% { opacity: 0; transform: translate(-50%, -50%) scale(0.8); }
          30% { opacity: 1; transform: translate(-50%, -50%) scale(1); }
          70% { opacity: 1; transform: translate(-50%, -50%) scale(1); }
          100% { opacity: 0; transform: translate(-50%, -50%) scale(0.8); }
        }
      `}</style>

      <nav className="navbar">
        <div className="nav-container">
          <h1>OTT Streaming</h1>
          <div className="nav-user">
            <button onClick={() => navigate('/videos')} className="btn-secondary">
              ← 목록으로
            </button>
            <button onClick={logout} className="btn-secondary">
              Logout
            </button>
          </div>
        </div>
      </nav>

      <div className="container">
        <div className="player-container">
          {/* Hero Section */}
          <div className="player-hero">
            <div className="player-hero-content">
              <h1>{video.title}</h1>
              <div className="video-meta">
                <span className="meta-item">
                  📅 등록일 <span>{new Date(video.upload_date || Date.now()).toLocaleDateString('ko-KR')}</span>
                </span>
                <span className="meta-item">
                  👁 조회수 <span>{(video.view_count || 0).toLocaleString()}</span>
                </span>
                <span className="meta-item">
                  ⏱ <span>{formatDuration(video.duration)}</span>
                </span>
              </div>
            </div>
          </div>

          {/* Resume Dialog */}
          {showResumeDialog && (
            <div className="resume-dialog">
              <div className="resume-content">
                <h3>시청 이력 발견</h3>
                <p>이전에 보던 위치부터 계속 시청하시겠습니까?</p>
                <div className="resume-time">
                  <span>{formatTime(savedPosition)}</span> / <span>{formatTime(video.duration)}</span>
                </div>
                <div className="progress-bar-container">
                  <div
                    className="progress-bar-resume"
                    style={{ width: `${(savedPosition / video.duration) * 100}%` }}
                  />
                </div>
                <div className="resume-buttons">
                  <button onClick={resumeVideo} className="btn-primary">
                    이어보기
                  </button>
                  <button onClick={startFromBeginning} className="btn-secondary">
                    처음부터 보기
                  </button>
                </div>
              </div>
            </div>
          )}

          {/* Video Player */}
          <video
            ref={videoRef}
            id="videoPlayer"
            controls
            width="100%"
            onPause={() => {
              if (videoRef.current) {
                saveWatchPosition(Math.floor(videoRef.current.currentTime));
              }
            }}
          >
            <source src={`http://localhost:8080/${videoPath}`} type="video/mp4" />
            Your browser does not support the video tag.
          </video>

          {/* Video Controls */}
          <div className="video-controls">
            <div className="time-jump-controls">
              <h4>특정 시간으로 이동</h4>
              <div className="time-input-group">
                <input type="number" id="jumpHours" min="0" max="23" placeholder="시" className="time-input" />
                <span>:</span>
                <input type="number" id="jumpMinutes" min="0" max="59" placeholder="분" className="time-input" />
                <span>:</span>
                <input type="number" id="jumpSeconds" min="0" max="59" placeholder="초" className="time-input" />
                <button onClick={jumpToTime} className="btn-primary">
                  이동
                </button>
              </div>
              <div className="quick-jump">
                <button onClick={() => skipTime(-10)} className="btn-secondary">-10초</button>
                <button onClick={() => skipTime(-30)} className="btn-secondary">-30초</button>
                <button onClick={() => skipTime(30)} className="btn-secondary">+30초</button>
                <button onClick={() => skipTime(60)} className="btn-secondary">+1분</button>
              </div>
            </div>
          </div>

          {/* 줄거리 Section */}
          <div className="story-section">
            <h2 className="section-title">줄거리</h2>
            <div className="story-content">
              <p>{video.description || '영상에 대한 설명이 없습니다.'}</p>
            </div>
          </div>

          {/* 전체회차 Section */}
          {allVideos.length > 0 && (
            <div className="episodes-section">
              <h2 className="section-title">전체회차</h2>
              <div className="episode-list">
                {allVideos.map((v) => (
                  <div
                    key={v.id}
                    className={`episode-card ${v.id == id ? 'current' : ''}`}
                    onClick={() => navigate(`/player/${v.id}`)}
                  >
                    <h4>{v.title}</h4>
                    <p style={{ fontSize: '0.85rem', color: '#999', margin: '5px 0' }}>
                      {formatDuration(v.duration)}
                    </p>
                    <p style={{ fontSize: '0.85rem', color: '#bbb' }}>
                      {v.description ? v.description.substring(0, 50) + '...' : ''}
                    </p>
                  </div>
                ))}
              </div>
            </div>
          )}

          {/* 추천 영상 Section */}
          {recommendations.length > 0 && (
            <div className="recommendations">
              <h2 className="section-title">추천 영상</h2>
              <div className="recommendation-list">
                {recommendations.map((rec) => (
                  <div key={rec.id} className="recommendation-card">
                    <img
                      src={`http://localhost:8080/${rec.thumbnail_path}`}
                      alt={rec.title}
                      onError={(e) => {
                        e.target.src = "data:image/svg+xml,<svg xmlns='http://www.w3.org/2000/svg' width='200' height='150'><rect width='200' height='150' fill='%23333'/><text x='50%' y='50%' fill='white' text-anchor='middle'>No Image</text></svg>";
                      }}
                    />
                    <div className="recommendation-info">
                      <h4>{rec.title}</h4>
                      <p>{rec.description || ''}</p>
                      <button
                        onClick={() => navigate(`/player/${rec.id}`)}
                        className="btn-primary"
                      >
                        시청하기
                      </button>
                    </div>
                  </div>
                ))}
              </div>
            </div>
          )}
        </div>
      </div>
    </>
  );
};

export default VideoPlayer;
