// 비디오 목록 컴포넌트
import { useState, useEffect } from 'react';
import { useNavigate } from 'react-router-dom';
import { videoAPI, watchHistoryAPI } from '../services/api';
import { logout, getCurrentUser, isAdmin as checkIsAdmin } from '../services/auth';
import CONFIG from '../config';

const VideoList = () => {
  const navigate = useNavigate();
  const [videos, setVideos] = useState([]);
  const [watchHistory, setWatchHistory] = useState([]);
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

      // 비디오 목록, 시청 이력, 이어보기 목록 병렬 로드
      const [videosResponse, historyResponse] = await Promise.all([
        videoAPI.getVideos(),
        watchHistoryAPI.getHistory(),
      ]);

      if (videosResponse.data?.success) {
        // 백엔드에서 video_id를 id로 매핑 (방어 코딩: videos가 undefined일 수 있음)
        const mappedVideos = (videosResponse.data?.videos || []).map(v => ({
          ...v,
          id: v.video_id || v.id  // video_id를 id로 매핑
        }));
        setVideos(mappedVideos);
      }

      // 시청 이력 설정 (방어 코딩)
      if (historyResponse.data?.success) {
        const history = historyResponse.data?.history || [];
        setWatchHistory(history);
      }

      setLoading(false);
    } catch (err) {
      console.error('영상 로딩 오류:', err);
      setError('서버에 연결할 수 없습니다');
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
      console.error('영상 이름 변경 오류:', err);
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
      console.error('영상 삭제 오류:', err);
      alert('서버와 연결할 수 없습니다.');
    }
  };

  // 비디오 카드 생성 - HOFLEX Neon Card
  const VideoCard = ({ video }) => {
    const watchData = watchHistory.find((h) => h.video_id === video.id);
    const hasDuration = Boolean(video.duration && video.duration > 0);
    const progressPercent = watchData
      ? hasDuration
        ? (watchData.position / video.duration) * 100
        : 100
      : 0;

    const thumbnailPath = video.thumbnail_path || `public/thumbnails/${video.title}.jpg`;

    return (
      <div className="group relative bg-zinc-950 border-2 border-zinc-900 overflow-hidden transition-all duration-300 hover:border-[#ccff00] hover:shadow-[0_0_25px_rgba(204,255,0,0.4)] hover:scale-[1.03] hover:z-10">
        {/* Thumbnail */}
        <div
          className="relative aspect-[2/3] cursor-pointer overflow-hidden bg-zinc-950"
          onClick={() => playVideo(video.id)}
        >
          <img
            src={`${CONFIG.API_BASE_URL}/${thumbnailPath}`}
            alt={video.title}
            loading="lazy"
            className="w-full h-full object-cover transition-all duration-500 group-hover:scale-110 group-hover:brightness-75"
            onError={(e) => {
              e.target.onerror = null;
              e.target.src = "data:image/svg+xml,%3Csvg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 300 169'%3E%3Crect fill='%23101010' width='300' height='169'/%3E%3Ctext fill='%23ccff00' x='50%25' y='50%25' dominant-baseline='middle' text-anchor='middle' font-family='Arial' font-size='48' font-weight='bold'%3E▶%3C/text%3E%3C/svg%3E";
            }}
          />

          {/* Play Overlay */}
          <div className="absolute inset-0 bg-black/70 opacity-0 group-hover:opacity-100 transition-opacity duration-300 flex items-center justify-center">
            <button
              className="w-14 h-14 bg-[#ccff00] text-black flex items-center justify-center text-2xl font-black transition-all hover:scale-110 hover:shadow-[0_0_30px_rgba(204,255,0,0.8)] border-2 border-[#ccff00]"
              aria-label="재생"
              onClick={(e) => {
                e.stopPropagation();
                playVideo(video.id);
              }}
            >
              ▶
            </button>
          </div>

          {/* Progress Bar */}
          {watchData && (
            <div className="absolute bottom-0 left-0 right-0 h-1 bg-zinc-800">
              <div
                className="h-full bg-[#ccff00] transition-all"
                style={{ width: `${Math.min(progressPercent, 100)}%` }}
              />
            </div>
          )}

          {/* Duration Badge */}
          <div className="absolute top-1 right-1 bg-black/90 px-1.5 py-0.5 text-[10px] text-zinc-300 font-mono">
            {formatDuration(video.duration)}
          </div>

          {/* Admin Controls */}
          {isAdmin && (
            <div className="absolute top-1 left-1 flex gap-1 opacity-0 group-hover:opacity-100 transition-opacity">
              <button
                className="w-6 h-6 bg-[#ccff00] text-black flex items-center justify-center hover:bg-white transition-colors text-xs"
                onClick={(e) => {
                  e.stopPropagation();
                  renameVideo(video.id, video.title);
                }}
                title="영상 이름 변경"
              >
                ✏️
              </button>
              <button
                className="w-6 h-6 bg-red-600 text-white flex items-center justify-center hover:bg-red-700 transition-colors text-sm font-bold"
                onClick={(e) => {
                  e.stopPropagation();
                  deleteVideo(video.id, video.title);
                }}
                title="영상 삭제"
              >
                ×
              </button>
            </div>
          )}
        </div>

        {/* Card Content - Compact */}
        <div className="p-2 space-y-1">
          <h3 className="text-white font-bold text-sm tracking-tight line-clamp-2 transition-colors duration-300 group-hover:text-[#ccff00]">
            {video.title}
          </h3>

          {/* Status Badge */}
          {watchData && (
            <div className="pt-1">
              <span className="text-[10px] text-[#ccff00] uppercase tracking-wider font-bold">
                시청 중 {Math.round(progressPercent)}%
              </span>
            </div>
          )}
        </div>
      </div>
    );
  };

  // 시간 포맷 (초 -> MM:SS 또는 HH:MM:SS)
  const formatDuration = (seconds) => {
    const total = Number.isFinite(seconds) ? Math.max(0, Math.floor(seconds)) : 0;
    const hours = Math.floor(total / 3600);
    const minutes = Math.floor((total % 3600) / 60);
    const secs = total % 60;

    if (hours > 0) {
      return `${hours}:${String(minutes).padStart(2, '0')}:${String(secs).padStart(2, '0')}`;
    }
    return `${minutes}:${String(secs).padStart(2, '0')}`;
  };

  return (
    <div className="min-h-screen bg-gradient-to-b from-zinc-900 to-black noise-texture">
      {/* HOFLEX Navigation Bar */}
      <nav className={`fixed top-0 left-0 right-0 z-50 transition-all duration-300 ${
        scrolled ? 'bg-[#050505]/95 backdrop-blur-sm border-b border-zinc-800' : 'bg-transparent'
      }`}>
        <div className="max-w-7xl mx-auto px-4 sm:px-6 lg:px-8 py-4">
          <div className="flex items-center justify-between">
            {/* Logo */}
            <h1 className="font-daegu text-[#ccff00] text-3xl md:text-4xl font-black tracking-tighter">
              HOFLEX
            </h1>

            {/* User Actions */}
            <div className="flex items-center gap-3">
              <span className="text-zinc-400 text-sm hidden sm:inline">
                {currentUser.username}
              </span>
              {isAdmin && (
                <>
                  <button
                    onClick={() => navigate('/admin')}
                    className="px-4 py-2 bg-zinc-900 text-[#ccff00] border-2 border-zinc-700 hover:border-[#ccff00] hover:shadow-[0_0_15px_rgba(204,255,0,0.3)] transition-all text-xs uppercase tracking-widest font-bold"
                  >
                    관리
                  </button>
                  <button
                    onClick={() => navigate('/upload')}
                    className="font-daegu px-5 py-2 bg-[#ccff00] text-black hover:shadow-[0_0_25px_rgba(204,255,0,0.5)] hover:scale-105 transition-all text-sm uppercase tracking-wider font-black"
                  >
                    업로드
                  </button>
                </>
              )}
              <button
                onClick={logout}
                className="px-4 py-2 border-2 border-zinc-700 text-zinc-400 hover:text-white hover:border-[#ccff00] hover:shadow-[0_0_15px_rgba(204,255,0,0.2)] transition-all text-xs uppercase tracking-widest"
              >
                로그아웃
              </button>
            </div>
          </div>
        </div>
      </nav>

      {/* Hero Section - Raw & Hip with Noise */}
      {!loading && (
        <div className="relative h-[60vh] md:h-[70vh] overflow-hidden noise-texture-strong">
          {/* Background Image - Cinematic Abstract */}
          <div className="absolute inset-0">
            <img
              src="https://images.unsplash.com/photo-1489599849927-2ee91cede3ba?q=80&w=2500&auto=format&fit=crop"
              alt="Hero Background"
              className="w-full h-full object-cover blur-sm scale-110 grayscale-[30%]"
              onError={(e) => {
                // Fallback to video thumbnail if Unsplash fails
                if (videos.length > 0) {
                  e.target.src = `${CONFIG.API_BASE_URL}/${videos[0].thumbnail_path || `public/thumbnails/${videos[0].title}.jpg`}`;
                } else {
                  e.target.style.display = 'none';
                }
              }}
            />
            <div className="absolute inset-0 bg-gradient-to-b from-zinc-900/90 via-black/70 to-black"></div>
          </div>

          {/* Massive Typography Overlay */}
          <div className="relative h-full flex flex-col items-center justify-center px-4">
            {/* Brand Logo - Top */}
            <div className="absolute top-12 md:top-16">
              <h1 className="font-daegu text-[#ccff00] text-6xl md:text-8xl font-black tracking-tighter leading-none opacity-80">
                HOFLEX
              </h1>
            </div>

            {/* Main Copy - Center */}
            <div className="text-center space-y-6">
              <h2 className="font-daegu text-5xl md:text-7xl lg:text-8xl font-black text-white tracking-tighter leading-none">
                취향을 플렉스하다
              </h2>
              <div className="h-1 w-32 bg-[#ccff00] shadow-[0_0_30px_rgba(204,255,0,0.7)] mx-auto"></div>
              <p className="text-zinc-400 text-sm md:text-base uppercase tracking-[0.5em] font-light">
                FLEX YOUR TASTE
              </p>
            </div>
          </div>

          {/* Scroll indicator */}
          <div className="absolute bottom-8 left-1/2 -translate-x-1/2 animate-bounce">
            <div className="w-6 h-10 border-2 border-[#ccff00] rounded-full flex items-start justify-center p-2">
              <div className="w-1 h-2 bg-[#ccff00] rounded-full"></div>
            </div>
          </div>
        </div>
      )}

      {/* Content Section - Magazine Style */}
      <div className="pt-12 pb-8 px-4 sm:px-6 lg:px-8">
        <div className="max-w-[1800px] mx-auto">
          <div className="mb-12">
            <h2 className="font-daegu text-4xl md:text-5xl font-black text-white tracking-tighter mb-3 leading-none">
              인기 추천 영화
            </h2>
            <div className="h-1.5 w-24 bg-[#ccff00] shadow-[0_0_20px_rgba(204,255,0,0.5)]"></div>
          </div>

          {/* Loading State */}
          {loading && (
            <div className="flex items-center justify-center py-20">
              <div className="text-center">
                <div className="inline-block w-16 h-16 border-4 border-[#ccff00] border-t-transparent rounded-full animate-spin mb-4"></div>
                <p className="text-zinc-400 uppercase tracking-widest text-sm">Loading...</p>
              </div>
            </div>
          )}

          {/* Error State */}
          {error && (
            <div className="bg-red-950/50 border-l-4 border-red-500 px-6 py-4 mb-8">
              <p className="text-red-300">{error}</p>
            </div>
          )}

          {/* Video Grid - Staggered Masonry Grid (Digital Magazine Style) */}
          <div className="grid grid-cols-2 sm:grid-cols-3 md:grid-cols-4 lg:grid-cols-5 xl:grid-cols-6 gap-3 md:gap-4">
            {videos.map((video, index) => (
              <div
                key={video.id}
                className={`${index % 3 === 1 ? 'md:translate-y-8' : index % 3 === 2 ? 'md:translate-y-16' : ''}`}
              >
                <VideoCard video={video} />
              </div>
            ))}
          </div>

          {/* Empty State */}
          {!loading && videos.length === 0 && (
            <div className="text-center py-20">
              <p className="text-zinc-500 text-lg">영상이 없습니다</p>
            </div>
          )}
        </div>
      </div>
    </div>
  );
};

export default VideoList;
