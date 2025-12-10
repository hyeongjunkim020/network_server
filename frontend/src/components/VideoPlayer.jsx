import { useEffect, useRef, useState, useCallback } from 'react';
import { useNavigate, useParams } from 'react-router-dom';
import { videoAPI, watchHistoryAPI, cancelVideoRequest } from '../services/api';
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

// SVG Icons
const Icons = {
  // 뒤로가기 화살표
  Back: () => (
    <svg width="24" height="24" viewBox="0 0 24 24" fill="none" stroke="currentColor" strokeWidth="2.5" strokeLinecap="round" strokeLinejoin="round">
      <path d="M19 12H5M12 19l-7-7 7-7"/>
    </svg>
  ),
  // 재생 아이콘
  Play: ({ size = 24 }) => (
    <svg width={size} height={size} viewBox="0 0 24 24" fill="currentColor">
      <path d="M8 5v14l11-7z"/>
    </svg>
  ),
  // 일시정지 아이콘
  Pause: ({ size = 24 }) => (
    <svg width={size} height={size} viewBox="0 0 24 24" fill="currentColor">
      <rect x="6" y="4" width="4" height="16" rx="1"/>
      <rect x="14" y="4" width="4" height="16" rx="1"/>
    </svg>
  ),
  // 10초 뒤로 (원형 화살표 + 중앙에 10)
  Rewind10: () => (
    <svg width="48" height="48" viewBox="0 0 48 48" fill="none">
      {/* 원형 화살표 */}
      <path
        d="M24 8V4l-6 6 6 6v-4a12 12 0 1 1-12 12"
        stroke="currentColor"
        strokeWidth="3"
        strokeLinecap="round"
        strokeLinejoin="round"
        fill="none"
      />
      {/* 중앙 텍스트 10 */}
      <text x="24" y="30" fill="currentColor" fontSize="14" fontWeight="bold" textAnchor="middle">10</text>
    </svg>
  ),
  // 10초 앞으로 (원형 화살표 + 중앙에 10)
  Forward10: () => (
    <svg width="48" height="48" viewBox="0 0 48 48" fill="none">
      {/* 원형 화살표 */}
      <path
        d="M24 8V4l6 6-6 6v-4a12 12 0 1 0 12 12"
        stroke="currentColor"
        strokeWidth="3"
        strokeLinecap="round"
        strokeLinejoin="round"
        fill="none"
      />
      {/* 중앙 텍스트 10 */}
      <text x="24" y="30" fill="currentColor" fontSize="14" fontWeight="bold" textAnchor="middle">10</text>
    </svg>
  ),
  // 볼륨 아이콘
  VolumeHigh: () => (
    <svg width="22" height="22" viewBox="0 0 24 24" fill="currentColor">
      <path d="M3 9v6h4l5 5V4L7 9H3zm13.5 3c0-1.77-1.02-3.29-2.5-4.03v8.05c1.48-.73 2.5-2.25 2.5-4.02zM14 3.23v2.06c2.89.86 5 3.54 5 6.71s-2.11 5.85-5 6.71v2.06c4.01-.91 7-4.49 7-8.77s-2.99-7.86-7-8.77z"/>
    </svg>
  ),
  VolumeMuted: () => (
    <svg width="22" height="22" viewBox="0 0 24 24" fill="currentColor">
      <path d="M16.5 12c0-1.77-1.02-3.29-2.5-4.03v2.21l2.45 2.45c.03-.2.05-.41.05-.63zm2.5 0c0 .94-.2 1.82-.54 2.64l1.51 1.51C20.63 14.91 21 13.5 21 12c0-4.28-2.99-7.86-7-8.77v2.06c2.89.86 5 3.54 5 6.71zM4.27 3L3 4.27 7.73 9H3v6h4l5 5v-6.73l4.25 4.25c-.67.52-1.42.93-2.25 1.18v2.06c1.38-.31 2.63-.95 3.69-1.81L19.73 21 21 19.73l-9-9L4.27 3zM12 4L9.91 6.09 12 8.18V4z"/>
    </svg>
  ),
  VolumeLow: () => (
    <svg width="22" height="22" viewBox="0 0 24 24" fill="currentColor">
      <path d="M7 9v6h4l5 5V4l-5 5H7z"/>
    </svg>
  ),
  // 전체화면 (대각선 화살표)
  Fullscreen: () => (
    <svg width="22" height="22" viewBox="0 0 24 24" fill="none" stroke="currentColor" strokeWidth="2" strokeLinecap="round" strokeLinejoin="round">
      <path d="M15 3h6v6M9 21H3v-6M21 3l-7 7M3 21l7-7"/>
    </svg>
  ),
  FullscreenExit: () => (
    <svg width="22" height="22" viewBox="0 0 24 24" fill="none" stroke="currentColor" strokeWidth="2" strokeLinecap="round" strokeLinejoin="round">
      <path d="M4 14h6v6M20 10h-6V4M14 10l7-7M3 21l7-7"/>
    </svg>
  )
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
  const seekDebounceRef = useRef(null);  // 시킹 debounce 타이머
  const stallTimeoutRef = useRef(null);  // 스트림 끊김 재연결 타이머
  const reconnectCountRef = useRef(0);   // QUIC 재연결 횟수
  const savedPositionRef = useRef(0);    // 에러 발생 전 위치 저장 (연속 에러 시 복원용)
  const hasPlayedRef = useRef(false);    // 한 번이라도 재생된 적 있는지 (초기 버퍼링 구분용)

  const [video, setVideo] = useState(null);
  const [loading, setLoading] = useState(true);
  const [currentTime, setCurrentTime] = useState(0);
  const [duration, setDuration] = useState(0);
  const [isPlaying, setIsPlaying] = useState(false);
  const [controlsVisible, setControlsVisible] = useState(true);
  const [volume, setVolume] = useState(1);
  const [previousVolume, setPreviousVolume] = useState(1);
  const [hoverState, setHoverState] = useState(null);
  const [previewImage, setPreviewImage] = useState('');
  const [savedPosition, setSavedPosition] = useState(0);
  const [error, setError] = useState('');
  const [showContinueModal, setShowContinueModal] = useState(false);
  const [userChoice, setUserChoice] = useState(null);
  const [showCenterIcon, setShowCenterIcon] = useState(null); // 'play' | 'pause' | null
  const [volumeHovered, setVolumeHovered] = useState(false);
  const [isFullscreen, setIsFullscreen] = useState(false);
  const [useQuic, setUseQuic] = useState(!!CONFIG.QUIC_URL);
  const [quicRetryCount, setQuicRetryCount] = useState(0);
  const [forceTcp, setForceTcp] = useState(false); // 순수 TCP 모드 강제
  const [showProtocolToggle, setShowProtocolToggle] = useState(false); // 프로토콜 토글 UI 표시
  const [isReconnecting, setIsReconnecting] = useState(false); // 재연결 중 상태
  const MAX_QUIC_RETRIES = 2;
  const MAX_RECONNECT_ATTEMPTS = 3; // 스트림 끊김 시 재연결 최대 시도 횟수
  const STALL_TIMEOUT = 2000; // 2초간 버퍼링 시 재연결 시도

  // QUIC 우선 시도, 실패 시 TCP 폴백
  const getStreamUrl = () => {
    if (!video) return '';

    // 순수 TCP 모드: 폴백 없이 TCP만 사용
    if (forceTcp) {
      return `${CONFIG.API_BASE_URL}/${video.file_path}`;
    }

    if (useQuic && CONFIG.QUIC_URL) {
      // QUIC: /stream/:id 엔드포인트 사용
      return `${CONFIG.QUIC_URL}/stream/${id}`;
    }
    // TCP: 기존 방식 (정적 파일 서빙)
    return `${CONFIG.API_BASE_URL}/${video.file_path}`;
  };

  const sourceUrl = getStreamUrl();

  // 프리뷰 비디오용 TCP URL (QUIC 리소스 경쟁 방지)
  const getPreviewStreamUrl = () => {
    if (!video) return '';
    // 프리뷰는 항상 TCP 사용 - 메인 비디오만 QUIC 사용
    return `${CONFIG.API_BASE_URL}/${video.file_path}`;
  };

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
        // 취소된 요청은 에러로 처리하지 않음 (컴포넌트 언마운트 시)
        if (err.name === 'CanceledError' || err.code === 'ERR_CANCELED') {
          console.log('[VideoPlayer] 요청 취소됨 (정상)');
          return;
        }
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

      // API 요청 취소
      cancelVideoRequest();

      // 비디오 스트림 명시적 정리 - QUIC 스트림 pending 방지
      if (videoRef.current) {
        // 시청 위치 저장
        persistPosition(videoRef.current.currentTime || 0);
        // 재생 중지 및 스트림 해제
        videoRef.current.pause();
        videoRef.current.src = '';
        videoRef.current.load();  // 버퍼 해제, 브라우저가 RESET_STREAM 전송
        console.log('[VideoPlayer] 메인 비디오 스트림 정리 완료');
      }

      // 프리뷰 비디오 스트림 정리
      if (previewVideoRef.current) {
        previewVideoRef.current.src = '';
        previewVideoRef.current.load();
        console.log('[VideoPlayer] 프리뷰 비디오 스트림 정리 완료');
      }
    };
  }, [id]);

  useEffect(() => {
    const videoEl = videoRef.current;
    if (!videoEl) return;

    const updateTime = () => {
      const time = videoEl.currentTime || 0;
      setCurrentTime(time);
      // 에러 대비 위치 저장 (0이 아닐 때만 - 연속 에러 시 복원용)
      if (time > 0) {
        savedPositionRef.current = time;
      }
    };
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
        setShowContinueModal(true);
        setControlsVisible(true);
      } else if (userChoice === 'continue') {
        videoEl.currentTime = savedPosition;
        videoEl.play().catch(() => setControlsVisible(true));
      } else if (userChoice === 'start-over') {
        videoEl.currentTime = 0;
        videoEl.play().catch(() => setControlsVisible(true));
      } else if (!hasSavedPosition) {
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

  // Cleanup debounce timer on unmount
  useEffect(() => {
    return () => {
      if (seekDebounceRef.current) {
        clearTimeout(seekDebounceRef.current);
      }
    };
  }, []);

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
    // 프리뷰는 TCP 사용 (QUIC 스트림 경쟁 방지)
    previewVideoRef.current.src = getPreviewStreamUrl();
    previewVideoRef.current.load();
  }, [video]);

  // 전체화면 상태 감지
  useEffect(() => {
    const handleFullscreenChange = () => {
      setIsFullscreen(!!document.fullscreenElement);
    };
    document.addEventListener('fullscreenchange', handleFullscreenChange);
    return () => document.removeEventListener('fullscreenchange', handleFullscreenChange);
  }, []);

  const handleMouseActivity = () => {
    setControlsVisible(true);
    clearTimeout(hideControlsRef.current);
    hideControlsRef.current = setTimeout(() => setControlsVisible(false), HIDE_DELAY);
  };

  // 중앙 아이콘 표시 함수
  const showCenterIconAnimation = useCallback((type) => {
    setShowCenterIcon(type);
    setTimeout(() => setShowCenterIcon(null), 500);
  }, []);

  const togglePlay = useCallback(() => {
    if (!videoRef.current) return;
    if (videoRef.current.paused) {
      videoRef.current.play();
      showCenterIconAnimation('play');
    } else {
      videoRef.current.pause();
      showCenterIconAnimation('pause');
    }
  }, [showCenterIconAnimation]);

  const skipTime = useCallback((seconds) => {
    if (!videoRef.current) return;
    const newTime = Math.min(Math.max(videoRef.current.currentTime + seconds, 0), duration || videoRef.current.duration || 0);
    videoRef.current.currentTime = newTime;
  }, [duration]);

  // 키보드 이벤트 핸들러
  useEffect(() => {
    const handleKeyDown = (e) => {
      // 모달이 열려있을 때는 키보드 이벤트 무시
      if (showContinueModal) return;

      switch (e.key) {
        case 'ArrowLeft':
          e.preventDefault();
          skipTime(-10);
          showCenterIconAnimation('rewind');
          break;
        case 'ArrowRight':
          e.preventDefault();
          skipTime(10);
          showCenterIconAnimation('forward');
          break;
        case ' ':
        case 'k':
          e.preventDefault();
          togglePlay();
          break;
        case 'm':
          e.preventDefault();
          if (volume > 0) {
            setPreviousVolume(volume);
            setVolume(0);
          } else {
            setVolume(previousVolume || 1);
          }
          break;
        case 'f':
          e.preventDefault();
          toggleFullscreen();
          break;
        case 'Escape':
          if (!document.fullscreenElement) {
            navigate('/videos');
          }
          break;
        default:
          break;
      }
    };

    window.addEventListener('keydown', handleKeyDown);
    return () => window.removeEventListener('keydown', handleKeyDown);
  }, [skipTime, togglePlay, showContinueModal, volume, previousVolume, navigate]);

  // 영상 클릭으로 재생/일시정지
  const handleVideoClick = (e) => {
    // 컨트롤 영역 클릭이 아닌 경우에만 토글
    if (e.target === videoRef.current || e.target.classList.contains('video-click-area')) {
      togglePlay();
    }
  };

  const handleProgressClick = (event) => {
    if (!progressRef.current || !videoRef.current || !duration) return;
    const rect = progressRef.current.getBoundingClientRect();
    const percent = (event.clientX - rect.left) / rect.width;
    const targetTime = Math.min(Math.max(percent, 0), 1) * duration;

    // 150ms debounce: 빠른 시킹 시 과도한 Range 요청 방지
    if (seekDebounceRef.current) {
      clearTimeout(seekDebounceRef.current);
    }
    seekDebounceRef.current = setTimeout(() => {
      if (videoRef.current) {
        videoRef.current.currentTime = targetTime;
      }
      seekDebounceRef.current = null;
    }, 150);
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

  const toggleMute = () => {
    if (volume > 0) {
      setPreviousVolume(volume);
      setVolume(0);
    } else {
      setVolume(previousVolume || 1);
    }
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
    navigate('/videos');
  };

  // QUIC 스트림 끊김 시 즉시 재연결 (같은 위치에서)
  const handleStreamStall = useCallback(() => {
    if (!videoRef.current || forceTcp || !useQuic) return;

    // 이미 재연결 중이면 무시
    if (isReconnecting) return;

    // 아직 한 번도 재생된 적 없으면 무시 (초기 버퍼링)
    if (!hasPlayedRef.current) {
      console.log('[QUIC] 초기 로드 중, stall 무시');
      return;
    }

    // 현재 위치 (0이면 저장된 위치 사용 - 연속 에러 대비)
    const currentPos = videoRef.current.currentTime > 0
      ? videoRef.current.currentTime
      : savedPositionRef.current;
    const wasPlaying = !videoRef.current.paused;

    // 이전 타이머 클리어
    if (stallTimeoutRef.current) {
      clearTimeout(stallTimeoutRef.current);
    }

    // 2초 대기 후 재연결 (일시적 버퍼링과 구분)
    stallTimeoutRef.current = setTimeout(() => {
      // 여전히 버퍼링 중인지 확인
      if (!videoRef.current) return;

      const buffered = videoRef.current.buffered;
      const hasEnoughBuffer = buffered.length > 0 &&
        buffered.end(buffered.length - 1) > currentPos + 1;

      // 버퍼가 충분하면 재연결 불필요
      if (hasEnoughBuffer) {
        console.log('[QUIC] 버퍼 충분, 재연결 불필요');
        return;
      }

      // 재연결 횟수 체크
      if (reconnectCountRef.current >= MAX_RECONNECT_ATTEMPTS) {
        console.warn('[QUIC] 최대 재연결 시도 초과, TCP로 폴백');
        setUseQuic(false);
        reconnectCountRef.current = 0;
        return;
      }

      reconnectCountRef.current += 1;
      console.log(`[QUIC] 스트림 끊김, 재연결 시도 ${reconnectCountRef.current}/${MAX_RECONNECT_ATTEMPTS} (위치: ${currentPos.toFixed(1)}s)`);

      setIsReconnecting(true);

      // 새 QUIC 연결 강제 (캐시 버스터로 브라우저가 새 연결 열도록)
      const newUrl = `${sourceUrl}${sourceUrl.includes('?') ? '&' : '?'}_t=${Date.now()}`;
      videoRef.current.src = newUrl;
      videoRef.current.load();

      // 5초 타임아웃: canplay 안 오면 재시도 (stalled 이벤트 유도)
      const connectionTimeout = setTimeout(() => {
        console.warn(`[QUIC] canplay 타임아웃 (5초), 재연결 유도 (${reconnectCountRef.current}/${MAX_RECONNECT_ATTEMPTS})`);
        setIsReconnecting(false);
        // src 변경으로 stalled 이벤트 유도 → handleStreamStall 다시 호출됨
        const retryUrl = `${sourceUrl}${sourceUrl.includes('?') ? '&' : '?'}_t=${Date.now()}`;
        if (videoRef.current) {
          videoRef.current.src = retryUrl;
          videoRef.current.load();
        }
      }, 5000);

      // canplay 이벤트에서 위치 복원 및 재생
      const handleCanPlay = () => {
        clearTimeout(connectionTimeout);
        if (videoRef.current) {
          videoRef.current.currentTime = currentPos;
          if (wasPlaying) {
            videoRef.current.play().catch(() => {});
          }
          setIsReconnecting(false);
          console.log(`[QUIC] 스트림 재연결 성공, 위치: ${currentPos.toFixed(1)}s`);
          // 재연결 성공 시 카운터 리셋 (5초 후)
          setTimeout(() => {
            reconnectCountRef.current = 0;
          }, 5000);
        }
      };

      // error 리스너 추가 (연결 실패 시 무한 대기 방지)
      const handleError = () => {
        clearTimeout(connectionTimeout);
        setIsReconnecting(false);
        // handleVideoError가 처리하도록 함
      };

      videoRef.current.addEventListener('canplay', handleCanPlay, { once: true });
      videoRef.current.addEventListener('error', handleError, { once: true });
    }, STALL_TIMEOUT);
  }, [forceTcp, useQuic, sourceUrl, isReconnecting]);

  // 스트림 재생 성공 시 재연결 카운터 리셋
  const handlePlaying = useCallback(() => {
    // 한 번이라도 재생되면 표시 (초기 버퍼링 구분용)
    hasPlayedRef.current = true;
    // 정상 재생 중이면 stall 타이머 클리어
    if (stallTimeoutRef.current) {
      clearTimeout(stallTimeoutRef.current);
      stallTimeoutRef.current = null;
    }
  }, []);

  // QUIC 스트리밍 실패 시 재시도 후 TCP로 폴백 (위치 복원 포함)
  const handleVideoError = useCallback((e) => {
    // 순수 TCP 모드: 폴백 없이 에러 표시
    if (forceTcp) {
      console.error('[VideoPlayer] TCP 모드 비디오 로드 실패:', e);
      setError('비디오를 재생할 수 없습니다. (TCP 모드)');
      return;
    }

    if (useQuic && CONFIG.QUIC_URL) {
      if (quicRetryCount < MAX_QUIC_RETRIES) {
        // 현재 위치 (0이면 저장된 위치 사용 - 연속 에러 대비)
        const currentPos = videoRef.current?.currentTime > 0
          ? videoRef.current.currentTime
          : savedPositionRef.current;
        const wasPlaying = videoRef.current && !videoRef.current.paused;

        console.warn(`[VideoPlayer] QUIC 재시도 ${quicRetryCount + 1}/${MAX_QUIC_RETRIES} (위치: ${currentPos.toFixed(1)}s)`);
        setQuicRetryCount(prev => prev + 1);
        setIsReconnecting(true);

        // 새 QUIC 연결 강제 (캐시 버스터로 브라우저가 새 연결 열도록)
        if (videoRef.current) {
          const newUrl = `${sourceUrl}${sourceUrl.includes('?') ? '&' : '?'}_t=${Date.now()}`;
          videoRef.current.src = newUrl;
          videoRef.current.load();

          // canplay 이벤트에서 위치 복원 및 재생 (loadedmetadata보다 안정적)
          const handleCanPlay = () => {
            if (videoRef.current) {
              videoRef.current.currentTime = currentPos;
              if (wasPlaying) {
                videoRef.current.play().catch(() => {});
              }
              setIsReconnecting(false);
              console.log(`[VideoPlayer] QUIC 재연결 성공, 위치: ${currentPos.toFixed(1)}s`);
            }
          };
          videoRef.current.addEventListener('canplay', handleCanPlay, { once: true });

          // 에러 시 재연결 상태 해제 (다음 handleVideoError 호출됨)
          videoRef.current.addEventListener('error', () => {
            setIsReconnecting(false);
          }, { once: true });
        }
      } else {
        console.warn('[VideoPlayer] QUIC 최대 재시도 초과, TCP로 폴백');
        setUseQuic(false);
        setQuicRetryCount(0);
        setIsReconnecting(false);
      }
    } else {
      console.error('[VideoPlayer] 비디오 로드 실패:', e);
      setError('비디오를 재생할 수 없습니다.');
    }
  }, [forceTcp, useQuic, quicRetryCount, sourceUrl]);

  // QUIC 스트림 끊김 감지 이벤트 리스너 (별도 useEffect)
  useEffect(() => {
    const videoEl = videoRef.current;
    if (!videoEl) return;

    videoEl.addEventListener('stalled', handleStreamStall);
    videoEl.addEventListener('waiting', handleStreamStall);
    videoEl.addEventListener('playing', handlePlaying);

    return () => {
      videoEl.removeEventListener('stalled', handleStreamStall);
      videoEl.removeEventListener('waiting', handleStreamStall);
      videoEl.removeEventListener('playing', handlePlaying);
      if (stallTimeoutRef.current) {
        clearTimeout(stallTimeoutRef.current);
      }
    };
  }, [handleStreamStall, handlePlaying]);

  // 볼륨 아이콘 결정
  const getVolumeIcon = () => {
    if (volume === 0) return <Icons.VolumeMuted />;
    if (volume < 0.5) return <Icons.VolumeLow />;
    return <Icons.VolumeHigh />;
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
        crossOrigin="use-credentials"
        onClick={handleVideoClick}
        onError={handleVideoError}
      />

      {/* 영상 클릭 영역 (컨트롤이 보일 때도 클릭 가능) */}
      <div
        className="video-click-area"
        onClick={handleVideoClick}
        style={{
          position: 'absolute',
          top: '15%',
          left: '10%',
          right: '10%',
          bottom: '25%',
          zIndex: controlsVisible ? 5 : 0,
          cursor: 'pointer'
        }}
      />

      {/* QUIC 재연결 중 표시 */}
      {isReconnecting && (
        <div className="reconnecting-overlay">
          <div className="reconnecting-spinner"></div>
          <span className="reconnecting-text">재연결 중...</span>
        </div>
      )}

      {/* 재생/일시정지/건너뛰기 아이콘 */}
      {showCenterIcon && (
        <div className={`action-icon-container ${showCenterIcon === 'rewind' ? 'left' : showCenterIcon === 'forward' ? 'right' : 'center'}`}>
          <div className={`action-icon ${showCenterIcon}`}>
            {showCenterIcon === 'play' && <Icons.Play size={56} />}
            {showCenterIcon === 'pause' && <Icons.Pause size={56} />}
            {showCenterIcon === 'rewind' && <Icons.Rewind10 />}
            {showCenterIcon === 'forward' && <Icons.Forward10 />}
          </div>
        </div>
      )}

      <div className={`cinema-overlay ${controlsVisible ? 'visible' : ''}`}>
        <div className="cinema-top">
          <button
            className="back-button"
            onClick={() => navigate('/videos')}
            aria-label="뒤로가기"
          >
            <Icons.Back />
          </button>
          <div className="title-overlay">{video.title}</div>
          <div style={{ width: '48px' }} /> {/* 균형을 위한 빈 공간 */}
        </div>

        <div className="cinema-bottom">
          <div className="progress-wrapper">
            <div
              className="progress-area"
              ref={progressRef}
              onClick={handleProgressClick}
              onMouseMove={handleProgressHover}
              onMouseLeave={handleProgressLeave}
            >
              <div className="progress-track">
                <div
                  className="progress-fill"
                  style={{ width: `${duration ? (currentTime / duration) * 100 : 0}%` }}
                />
                <div
                  className="progress-thumb"
                  style={{ left: `${duration ? (currentTime / duration) * 100 : 0}%` }}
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
                  <div className="preview-thumbnail">
                    {previewImage ? (
                      <img src={previewImage} alt="미리보기" />
                    ) : (
                      <div className="preview-placeholder">로딩 중...</div>
                    )}
                  </div>
                  <div className="preview-time">{formatTime(hoverState.time)}</div>
                </div>
              )}
            </div>
          </div>

          <div className="controls-row">
            <div className="controls-left">
              <button className="control-btn play-btn" onClick={togglePlay} aria-label={isPlaying ? '일시정지' : '재생'}>
                {isPlaying ? <Icons.Pause size={24} /> : <Icons.Play size={24} />}
              </button>

              <div
                className={`volume-wrapper ${volumeHovered ? 'expanded' : ''}`}
                onMouseEnter={() => setVolumeHovered(true)}
                onMouseLeave={() => setVolumeHovered(false)}
              >
                <button className="control-btn volume-btn" onClick={toggleMute} aria-label="볼륨">
                  {getVolumeIcon()}
                </button>
                <div className="volume-slider-container">
                  <input
                    type="range"
                    min="0"
                    max="1"
                    step="0.05"
                    value={volume}
                    onChange={handleVolume}
                    className="volume-slider"
                    style={{ '--volume-percent': `${volume * 100}%` }}
                  />
                </div>
              </div>

              {/* 시간 표시: 현재 / 전체 */}
              <span className="time-display">
                {formatTime(currentTime)} / {formatTime(duration)}
              </span>
            </div>

            <div className="controls-right">
              {/* 프로토콜 선택 토글 */}
              {CONFIG.QUIC_URL && (
                <div className="protocol-toggle-container">
                  <button
                    className="control-btn protocol-toggle-btn"
                    onClick={() => setShowProtocolToggle((prev) => !prev)}
                    aria-label="프로토콜 선택"
                    title={`현재: ${forceTcp ? 'TCP' : useQuic ? 'QUIC' : 'TCP (폴백)'}`}
                  >
                    <span className={`protocol-indicator ${useQuic && !forceTcp ? 'quic' : 'tcp'}`}>
                      {useQuic && !forceTcp ? 'H3' : 'TCP'}
                    </span>
                  </button>

                  {showProtocolToggle && (
                    <div className="protocol-dropdown">
                      <button
                        className={`protocol-option ${!forceTcp && useQuic ? 'active' : ''}`}
                        onClick={() => {
                          const currentPos = videoRef.current?.currentTime || 0;
                          const wasPlaying = !videoRef.current?.paused;
                          setForceTcp(false);
                          setUseQuic(true);
                          setShowProtocolToggle(false);
                          setQuicRetryCount(0);
                          videoRef.current?.load();
                          // 위치 복원 및 자동 재생
                          const restorePlayback = () => {
                            if (videoRef.current) {
                              videoRef.current.currentTime = currentPos;
                              if (wasPlaying) videoRef.current.play();
                            }
                          };
                          videoRef.current?.addEventListener('loadedmetadata', restorePlayback, { once: true });
                        }}
                      >
                        <span className="protocol-badge quic">QUIC/H3</span>
                        <span className="protocol-desc">빠른 스트리밍 (권장)</span>
                      </button>
                      <button
                        className={`protocol-option ${forceTcp ? 'active' : ''}`}
                        onClick={() => {
                          const currentPos = videoRef.current?.currentTime || 0;
                          const wasPlaying = !videoRef.current?.paused;
                          setForceTcp(true);
                          setUseQuic(false);
                          setShowProtocolToggle(false);
                          videoRef.current?.load();
                          // 위치 복원 및 자동 재생
                          const restorePlayback = () => {
                            if (videoRef.current) {
                              videoRef.current.currentTime = currentPos;
                              if (wasPlaying) videoRef.current.play();
                            }
                          };
                          videoRef.current?.addEventListener('loadedmetadata', restorePlayback, { once: true });
                        }}
                      >
                        <span className="protocol-badge tcp">TCP</span>
                        <span className="protocol-desc">호환성 모드</span>
                      </button>
                    </div>
                  )}
                </div>
              )}

              <button className="control-btn" onClick={toggleFullscreen} aria-label="전체화면">
                {isFullscreen ? <Icons.FullscreenExit /> : <Icons.Fullscreen />}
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
        crossOrigin="use-credentials"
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
