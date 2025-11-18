import { useEffect, useRef, useState } from 'react';
import { useNavigate, useParams } from 'react-router-dom';
import { videoAPI, watchHistoryAPI } from '../services/api';
import { logout } from '../services/auth';
import CONFIG from '../config';
import ContinueWatchingModal from './ContinueWatchingModal';

const HIDE_DELAY = 3000;

const formatTime = (seconds = 0) => {
  if (!Number.isFinite(seconds)) return '00:00';
  const total = Math.max(seconds, 0);
  const hrs = Math.floor(total / 3600);
  const mins = Math.floor((total % 3600) / 60);
  const secs = Math.floor(total % 60);
  if (hrs > 0) {
    return `${String(hrs).padStart(2, '0')}:${String(mins).padStart(2, '0')}:${String(secs).padStart(2, '0')}`;
  }
  return `${String(mins).padStart(2, '0')}:${String(secs).padStart(2, '0')}`;
};

const VideoPlayer = () => {
  const { id } = useParams();
  const navigate = useNavigate();
  const videoRef = useRef(null);
  const previewVideoRef = useRef(null);
  const previewCanvasRef = useRef(null);
  const progressRef = useRef(null);
  const rootRef = useRef(null);
  const hideControlsRef = useRef(null);
  const saveIntervalRef = useRef(null);
  const previewBusyRef = useRef(false);
  const previewTargetRef = useRef(null);

  const [video, setVideo] = useState(null);
  const [loading, setLoading] = useState(true);
  const [currentTime, setCurrentTime] = useState(0);
  const [duration, setDuration] = useState(0);
  const [isPlaying, setIsPlaying] = useState(false);
  const [controlsVisible, setControlsVisible] = useState(true);
  const [volume, setVolume] = useState(1);
  const [hoverState, setHoverState] = useState(null);
  const [previewImage, setPreviewImage] = useState('');
  const [savedPosition, setSavedPosition] = useState(0);
  const [error, setError] = useState('');
  const [showContinueModal, setShowContinueModal] = useState(false);
  const [userChoice, setUserChoice] = useState(null);

  const sourceUrl = video ? `${CONFIG.API_BASE_URL}/${video.file_path}` : '';

  useEffect(() => {
    const loadVideo = async () => {
      try {
        setLoading(true);
        const response = await videoAPI.getVideo(id);
        if (response.data.success) {
          setVideo(response.data.video);
          setSavedPosition(response.data.watchPosition || 0);
        } else {
          setError('비디오를 찾을 수 없습니다.');
        }
      } catch (err) {
        console.error('영상 로딩 오류:', err);
        setError('서버와 연결할 수 없습니다.');
      } finally {
        setLoading(false);
      }
    };
    if (id) {
      loadVideo();
    }
    return () => {
      clearInterval(saveIntervalRef.current);
      clearTimeout(hideControlsRef.current);
    };
  }, [id]);

  useEffect(() => {
    const videoEl = videoRef.current;
    if (!videoEl) return;

    const updateTime = () => setCurrentTime(videoEl.currentTime || 0);
    const updateDuration = () => setDuration(videoEl.duration || 0);
    const onPlay = () => setIsPlaying(true);
    const onPause = () => setIsPlaying(false);

    videoEl.addEventListener('timeupdate', updateTime);
    videoEl.addEventListener('loadedmetadata', updateDuration);
    videoEl.addEventListener('play', onPlay);
    videoEl.addEventListener('pause', onPause);

    return () => {
      videoEl.removeEventListener('timeupdate', updateTime);
      videoEl.removeEventListener('loadedmetadata', updateDuration);
      videoEl.removeEventListener('play', onPlay);
      videoEl.removeEventListener('pause', onPause);
    };
  }, [video]);

  useEffect(() => {
    if (!video || !videoRef.current) return;

    const videoEl = videoRef.current;

    const handleMetadataLoaded = () => {
      const hasSavedPosition = savedPosition > 5 && savedPosition < (videoEl.duration || Infinity) * 0.9;

      if (hasSavedPosition && userChoice === null) {
        // 저장된 시청 위치가 있으면 모달 표시
        setShowContinueModal(true);
        setControlsVisible(true);
      } else if (userChoice === 'continue') {
        // 이어보기 선택
        videoEl.currentTime = savedPosition;
        videoEl.play().catch(() => setControlsVisible(true));
      } else if (userChoice === 'start-over') {
        // 처음부터 보기 선택
        videoEl.currentTime = 0;
        videoEl.play().catch(() => setControlsVisible(true));
      } else if (!hasSavedPosition) {
        // 저장된 위치가 없으면 바로 재생
        videoEl.play().catch(() => setControlsVisible(true));
      }
    };

    if (videoEl.readyState >= 1) {
      handleMetadataLoaded();
    } else {
      videoEl.addEventListener('loadedmetadata', handleMetadataLoaded, { once: true });
    }
  }, [video, savedPosition, userChoice]);

  useEffect(() => {
    const videoEl = videoRef.current;
    if (videoEl) {
      videoEl.volume = volume;
      videoEl.muted = volume === 0;
    }
  }, [volume]);

  const persistPosition = (time) => {
    if (!id) return;
    watchHistoryAPI.savePosition(id, Math.floor(time)).catch(() => {});
  };

  useEffect(() => {
    if (!id) return;
    saveIntervalRef.current = setInterval(() => {
      if (videoRef.current) {
        persistPosition(videoRef.current.currentTime || 0);
      }
    }, 15000);
    return () => clearInterval(saveIntervalRef.current);
  }, [id]);

  useEffect(() => {
    const handleBeforeUnload = () => {
      if (videoRef.current) {
        persistPosition(videoRef.current.currentTime || 0);
      }
    };
    window.addEventListener('beforeunload', handleBeforeUnload);
    return () => {
      window.removeEventListener('beforeunload', handleBeforeUnload);
      if (videoRef.current) {
        persistPosition(videoRef.current.currentTime || 0);
      }
    };
  }, [id]);

  useEffect(() => {
    if (!previewVideoRef.current || !video) return;
    previewVideoRef.current.src = sourceUrl;
    previewVideoRef.current.load();
  }, [video, sourceUrl]);

  const handleMouseActivity = () => {
    setControlsVisible(true);
    clearTimeout(hideControlsRef.current);
    hideControlsRef.current = setTimeout(() => setControlsVisible(false), HIDE_DELAY);
  };

  const togglePlay = () => {
    if (!videoRef.current) return;
    if (videoRef.current.paused) {
      videoRef.current.play();
    } else {
      videoRef.current.pause();
    }
  };

  const skipTime = (seconds) => {
    if (!videoRef.current) return;
    const newTime = Math.min(Math.max(videoRef.current.currentTime + seconds, 0), duration || videoRef.current.duration || 0);
    videoRef.current.currentTime = newTime;
  };

  const handleProgressClick = (event) => {
    if (!progressRef.current || !videoRef.current || !duration) return;
    const rect = progressRef.current.getBoundingClientRect();
    const percent = (event.clientX - rect.left) / rect.width;
    videoRef.current.currentTime = Math.min(Math.max(percent, 0), 1) * duration;
  };

  const requestPreviewFrame = (time) => {
    const pv = previewVideoRef.current;
    const canvas = previewCanvasRef.current;
    if (!pv || !canvas) return;
    if (pv.readyState === 0) {
      pv.addEventListener('loadedmetadata', () => requestPreviewFrame(time), { once: true });
      return;
    }
    previewTargetRef.current = time;
    if (previewBusyRef.current) return;
    previewBusyRef.current = true;

    const capture = () => {
      const ctx = canvas.getContext('2d');
      canvas.width = 320;
      canvas.height = 180;
      ctx.drawImage(pv, 0, 0, canvas.width, canvas.height);
      setPreviewImage(canvas.toDataURL('image/jpeg'));
      previewBusyRef.current = false;
      if (previewTargetRef.current !== time) {
        requestPreviewFrame(previewTargetRef.current);
      }
    };

    pv.addEventListener('seeked', capture, { once: true });
    pv.currentTime = Math.min(Math.max(time, 0), pv.duration || time);
  };

  const handleProgressHover = (event) => {
    if (!progressRef.current || !duration) return;
    const rect = progressRef.current.getBoundingClientRect();
    const clampedX = Math.min(Math.max(event.clientX - rect.left, 0), rect.width);
    const percent = rect.width === 0 ? 0 : clampedX / rect.width;
    const time = percent * duration;
    setHoverState({ position: clampedX, percent, time });
    requestPreviewFrame(time);
  };

  const handleProgressLeave = () => {
    setHoverState(null);
  };

  const handleVolume = (event) => {
    setVolume(Number(event.target.value));
  };

  const toggleFullscreen = () => {
    if (!rootRef.current) return;
    if (!document.fullscreenElement) {
      rootRef.current.requestFullscreen?.();
    } else {
      document.exitFullscreen?.();
    }
  };

  const handleContinue = () => {
    setUserChoice('continue');
    setShowContinueModal(false);
  };

  const handleStartOver = () => {
    setUserChoice('start-over');
    setShowContinueModal(false);
  };

  const handleModalClose = () => {
    setShowContinueModal(false);
    // 모달을 닫으면 처음부터 재생
    setUserChoice('start-over');
  };

  if (loading) {
    return <div className="loading">영상 불러오는 중...</div>;
  }

  if (error) {
    return <div className="error-message show">{error}</div>;
  }

  if (!video) {
    return <div className="error-message show">비디오를 찾을 수 없습니다.</div>;
  }

  return (
    <div
      className={`cinema-root ${!showContinueModal && !controlsVisible ? 'hide-cursor' : ''}`}
      ref={rootRef}
      onMouseMove={handleMouseActivity}
      onMouseLeave={() => setControlsVisible(false)}
    >
      <video
        ref={videoRef}
        className="cinema-video"
        src={sourceUrl}
        playsInline
        crossOrigin="anonymous"
      />

      <div className={`cinema-overlay ${controlsVisible ? 'visible' : ''}`}>
        <div className="cinema-top">
          <button
            className="icon-button"
            onClick={() => navigate('/videos')}
            aria-label="뒤로가기"
          >
            ←
          </button>
          <div className="title-overlay">{video.title}</div>
          <button className="icon-button" onClick={logout}>
            ⎋
          </button>
        </div>

        <div className="cinema-bottom">
          <div className="progress-area">
            <div
              className="progress-track"
              ref={progressRef}
              onClick={handleProgressClick}
              onMouseMove={handleProgressHover}
              onMouseLeave={handleProgressLeave}
            >
              <div
                className="progress-fill"
                style={{ width: `${duration ? (currentTime / duration) * 100 : 0}%` }}
              />
              {hoverState && (
                <div
                  className="progress-hover"
                  style={{ left: `${hoverState.percent * 100}%` }}
                />
              )}
            </div>
            {hoverState && (
              <div
                className="preview-bubble"
                style={{ left: `${hoverState.percent * 100}%` }}
              >
                {previewImage ? (
                  <img src={previewImage} alt="미리보기" />
                ) : (
                  <div className="preview-placeholder">로딩 중...</div>
                )}
                <span>{formatTime(hoverState.time)}</span>
              </div>
            )}
          </div>

          <div className="controls-row">
            <div className="controls-left">
              <button className="control-button" onClick={togglePlay}>
                {isPlaying ? '⏸' : '▶'}
              </button>
              <button className="control-button" onClick={() => skipTime(-10)}>
                ⏪ 10
              </button>
              <button className="control-button" onClick={() => skipTime(10)}>
                10 ⏩
              </button>
              <div className="volume-control">
                <span role="img" aria-label="음량">
                  🔊
                </span>
                <input
                  type="range"
                  min="0"
                  max="1"
                  step="0.05"
                  value={volume}
                  onChange={handleVolume}
                />
              </div>
              <span className="time-label">
                {formatTime(currentTime)} / {formatTime(duration)}
              </span>
            </div>

            <div className="controls-right">
              <button className="control-button" onClick={toggleFullscreen}>
                ⤢
              </button>
            </div>
          </div>
        </div>
      </div>

      <video
        ref={previewVideoRef}
        className="preview-probe"
        muted
        preload="auto"
        crossOrigin="anonymous"
        style={{ display: 'none' }}
      />
      <canvas ref={previewCanvasRef} style={{ display: 'none' }} />

      {showContinueModal && (
        <ContinueWatchingModal
          position={savedPosition}
          duration={duration}
          onContinue={handleContinue}
          onStartOver={handleStartOver}
          onClose={handleModalClose}
        />
      )}
    </div>
  );
};

export default VideoPlayer;
