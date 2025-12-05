import { useState, useEffect } from 'react';
import { Link } from 'react-router-dom';
import AdminNav from './AdminNav';
import ConfirmModal from './modals/ConfirmModal';
import CONFIG from '../../config';
import {
  FilmIcon,
  TrashIcon,
  FolderOpenIcon,
  PlusIcon,
  PlayIcon,
  ClockIcon,
  ServerStackIcon,
  MagnifyingGlassIcon,
  ArrowPathIcon,
  ExclamationTriangleIcon
} from '@heroicons/react/24/outline';
import adminAPI from '../../services/adminAPI';
import { videoAPI } from '../../services/api';

/**
 * 영상 관리 컴포넌트
 * 영상 목록, 삭제, 폴더 스캔
 */
const AdminVideos = () => {
  const [videos, setVideos] = useState([]);
  const [loading, setLoading] = useState(true);
  const [scanning, setScanning] = useState(false);
  const [error, setError] = useState(null);
  const [searchTerm, setSearchTerm] = useState('');
  const [showConfirmModal, setShowConfirmModal] = useState(false);
  const [selectedVideo, setSelectedVideo] = useState(null);
  const [successMessage, setSuccessMessage] = useState('');
  const [stats, setStats] = useState({
    total_videos: 0,
    total_size: 0,
    total_duration: 0,
    total_views: 0
  });

  useEffect(() => {
    fetchVideos();
  }, []);

  useEffect(() => {
    if (successMessage) {
      const timer = setTimeout(() => setSuccessMessage(''), 3000);
      return () => clearTimeout(timer);
    }
  }, [successMessage]);

  const fetchVideos = async () => {
    try {
      setLoading(true);
      setError(null);
      const data = await adminAPI.getAllVideos();
      setVideos(data.videos || []);

      // 통계 계산
      const totalSize = data.videos.reduce((sum, v) => sum + (v.file_size || 0), 0);
      const totalDuration = data.videos.reduce((sum, v) => sum + (v.duration || 0), 0);
      const totalViews = data.videos.reduce((sum, v) => sum + (v.view_count || 0), 0);

      setStats({
        total_videos: data.videos.length,
        total_size: totalSize,
        total_duration: totalDuration,
        total_views: totalViews
      });
    } catch (err) {
      console.error('Failed to fetch videos:', err);
      setError('영상 목록을 불러오는데 실패했습니다.');
    } finally {
      setLoading(false);
    }
  };

  const handleScanFolder = async () => {
    try {
      setScanning(true);
      setError(null);
      const data = await adminAPI.scanVideos();

      if (data.success) {
        setSuccessMessage(`폴더 스캔 완료: ${data.videos_added || 0}개의 새 영상이 추가되었습니다.`);
        fetchVideos(); // 목록 새로고침
      } else {
        setError(data.message || '폴더 스캔에 실패했습니다.');
      }
    } catch (err) {
      console.error('Failed to scan folder:', err);
      setError('폴더 스캔 중 오류가 발생했습니다.');
    } finally {
      setScanning(false);
    }
  };

  const handleDeleteVideo = (video) => {
    setSelectedVideo(video);
    setShowConfirmModal(true);
  };

  const handleConfirmDelete = async () => {
    try {
      // 완전 삭제 (DB + 파일 + 썸네일)
      await videoAPI.deleteVideo(selectedVideo.video_id);
      setSuccessMessage(`"${selectedVideo.title}" 영상이 완전히 삭제되었습니다.`);
      setShowConfirmModal(false);
      fetchVideos();
    } catch (err) {
      console.error('Failed to delete video:', err);
      alert(err.response?.data?.message || '영상 삭제에 실패했습니다.');
    }
  };

  const formatBytes = (bytes) => {
    if (!bytes || bytes === 0) return '0 Bytes';
    const k = 1024;
    const sizes = ['Bytes', 'KB', 'MB', 'GB', 'TB'];
    const i = Math.floor(Math.log(bytes) / Math.log(k));
    return parseFloat((bytes / Math.pow(k, i)).toFixed(2)) + ' ' + sizes[i];
  };

  const formatDuration = (seconds) => {
    if (!seconds) return '00:00';
    const hours = Math.floor(seconds / 3600);
    const minutes = Math.floor((seconds % 3600) / 60);
    const secs = Math.floor(seconds % 60);

    if (hours > 0) {
      return `${hours}:${minutes.toString().padStart(2, '0')}:${secs.toString().padStart(2, '0')}`;
    }
    return `${minutes}:${secs.toString().padStart(2, '0')}`;
  };

  const filteredVideos = videos.filter(video =>
    video.title.toLowerCase().includes(searchTerm.toLowerCase()) ||
    video.file_path?.toLowerCase().includes(searchTerm.toLowerCase())
  );

  return (
    <div className="min-h-screen bg-[#050505]">
      <AdminNav />

      <div className="pt-20 px-4 pb-8">
        <div className="max-w-7xl mx-auto">
          {/* 헤더 */}
          <div className="mb-12">
            <h1 className="font-daegu text-5xl md:text-7xl font-black text-white tracking-tighter mb-3 leading-none">
              영상 관리
            </h1>
            <div className="h-1.5 w-32 bg-[#ccff00] shadow-[0_0_20px_rgba(204,255,0,0.5)] mb-4"></div>
            <p className="text-zinc-500 text-sm uppercase tracking-widest mb-2">
              Video Management
            </p>
            <p className="text-zinc-400">영상을 관리하고 새로운 영상을 추가합니다</p>
          </div>

          {/* 성공 메시지 */}
          {successMessage && (
            <div className="mb-6 bg-[#ccff00]/10 border-l-4 border-[#ccff00] px-6 py-4">
              <p className="text-[#ccff00] font-medium">{successMessage}</p>
            </div>
          )}

          {/* 에러 메시지 */}
          {error && (
            <div className="mb-6 bg-red-950/50 border-l-4 border-red-500 px-6 py-4">
              <p className="text-red-300">{error}</p>
            </div>
          )}

          {/* 통계 카드 */}
          <div className="grid grid-cols-1 md:grid-cols-4 gap-6 mb-8">
            <div className="bg-zinc-900 border-2 border-zinc-800 p-6 transition-all duration-300 hover:border-[#ccff00] hover:shadow-[0_0_20px_rgba(204,255,0,0.3)]">
              <div className="flex items-start justify-between mb-4">
                <div className="p-3 bg-[#ccff00]/10 border border-[#ccff00]/30">
                  <FilmIcon className="w-6 h-6 text-[#ccff00]" />
                </div>
              </div>
              <p className="text-zinc-500 text-xs uppercase tracking-wider mb-2">전체 영상</p>
              <p className="text-3xl font-black text-white">{stats.total_videos}</p>
            </div>
            <div className="bg-zinc-900 border-2 border-zinc-800 p-6 transition-all duration-300 hover:border-[#ccff00] hover:shadow-[0_0_20px_rgba(204,255,0,0.3)]">
              <div className="flex items-start justify-between mb-4">
                <div className="p-3 bg-[#ccff00]/10 border border-[#ccff00]/30">
                  <ServerStackIcon className="w-6 h-6 text-[#ccff00]" />
                </div>
              </div>
              <p className="text-zinc-500 text-xs uppercase tracking-wider mb-2">총 용량</p>
              <p className="text-3xl font-black text-white">{formatBytes(stats.total_size)}</p>
            </div>
            <div className="bg-zinc-900 border-2 border-zinc-800 p-6 transition-all duration-300 hover:border-[#ccff00] hover:shadow-[0_0_20px_rgba(204,255,0,0.3)]">
              <div className="flex items-start justify-between mb-4">
                <div className="p-3 bg-[#ccff00]/10 border border-[#ccff00]/30">
                  <ClockIcon className="w-6 h-6 text-[#ccff00]" />
                </div>
              </div>
              <p className="text-zinc-500 text-xs uppercase tracking-wider mb-2">총 재생시간</p>
              <p className="text-3xl font-black text-white">{formatDuration(stats.total_duration)}</p>
            </div>
            <div className="bg-zinc-900 border-2 border-zinc-800 p-6 transition-all duration-300 hover:border-[#ccff00] hover:shadow-[0_0_20px_rgba(204,255,0,0.3)]">
              <div className="flex items-start justify-between mb-4">
                <div className="p-3 bg-[#ccff00]/10 border border-[#ccff00]/30">
                  <PlayIcon className="w-6 h-6 text-[#ccff00]" />
                </div>
              </div>
              <p className="text-zinc-500 text-xs uppercase tracking-wider mb-2">총 조회수</p>
              <p className="text-3xl font-black text-white">{stats.total_views.toLocaleString()}</p>
            </div>
          </div>

          {/* 상단 액션 바 */}
          <div className="mb-6 flex flex-col sm:flex-row gap-4 justify-between items-start sm:items-center">
            {/* 검색 바 */}
            <div className="relative w-full sm:w-96">
              <MagnifyingGlassIcon className="absolute left-4 top-1/2 transform -translate-y-1/2 w-5 h-5 text-zinc-500" />
              <input
                type="text"
                placeholder="영상 제목 또는 파일명으로 검색..."
                value={searchTerm}
                onChange={(e) => setSearchTerm(e.target.value)}
                className="w-full pl-12 pr-4 py-3 bg-zinc-900 border-2 border-zinc-800 text-white focus:border-[#ccff00] focus:outline-none transition-colors uppercase tracking-wider text-xs"
              />
            </div>

            {/* 액션 버튼 */}
            <div className="flex gap-3">
              <button
                onClick={handleScanFolder}
                disabled={scanning}
                className="flex items-center px-6 py-3 border-2 border-zinc-700 text-zinc-400 hover:text-white hover:border-zinc-500 transition-all text-xs uppercase tracking-wider font-bold disabled:opacity-50 disabled:cursor-not-allowed"
              >
                {scanning ? (
                  <>
                    <ArrowPathIcon className="w-4 h-4 mr-2 animate-spin" />
                    스캔 중...
                  </>
                ) : (
                  <>
                    <FolderOpenIcon className="w-4 h-4 mr-2" />
                    폴더 스캔
                  </>
                )}
              </button>
              <Link
                to="/upload"
                className="flex items-center px-6 py-3 bg-[#ccff00] text-black hover:shadow-[0_0_20px_rgba(204,255,0,0.3)] transition-all text-xs uppercase tracking-wider font-bold"
              >
                <PlusIcon className="w-4 h-4 mr-2" />
                영상 업로드
              </Link>
            </div>
          </div>

          {/* 영상 테이블 */}
          {loading ? (
            <div className="bg-zinc-900 border-2 border-zinc-800 p-8">
              <div className="animate-pulse">
                <div className="h-10 bg-zinc-800 mb-4"></div>
                {[1, 2, 3].map(i => (
                  <div key={i} className="h-20 bg-zinc-800 mb-2"></div>
                ))}
              </div>
            </div>
          ) : (
            <div className="bg-zinc-900 border-2 border-zinc-800 overflow-hidden">
              <div className="overflow-x-auto">
                <table className="w-full">
                  <thead className="bg-[#050505] border-b-2 border-zinc-800">
                    <tr>
                      <th className="px-6 py-4 text-left text-xs font-bold text-zinc-500 uppercase tracking-wider">
                        썸네일
                      </th>
                      <th className="px-6 py-4 text-left text-xs font-bold text-zinc-500 uppercase tracking-wider">
                        제목
                      </th>
                      <th className="px-6 py-4 text-left text-xs font-bold text-zinc-500 uppercase tracking-wider">
                        파일명
                      </th>
                      <th className="px-6 py-4 text-left text-xs font-bold text-zinc-500 uppercase tracking-wider">
                        크기
                      </th>
                      <th className="px-6 py-4 text-left text-xs font-bold text-zinc-500 uppercase tracking-wider">
                        재생시간
                      </th>
                      <th className="px-6 py-4 text-left text-xs font-bold text-zinc-500 uppercase tracking-wider">
                        조회수
                      </th>
                      <th className="px-6 py-4 text-left text-xs font-bold text-zinc-500 uppercase tracking-wider">
                        업로드일
                      </th>
                      <th className="px-6 py-4 text-right text-xs font-bold text-zinc-500 uppercase tracking-wider">
                        작업
                      </th>
                    </tr>
                  </thead>
                  <tbody className="divide-y divide-zinc-800">
                    {filteredVideos.map((video) => (
                      <tr
                        key={video.video_id}
                        className="hover:bg-zinc-800/50 transition-colors duration-200"
                      >
                        <td className="px-6 py-4 whitespace-nowrap">
                          {video.thumbnail_path ? (
                            <img
                              src={`${CONFIG.API_BASE_URL}/${video.thumbnail_path}`}
                              alt={video.title}
                              className="w-24 h-14 object-cover border-2 border-zinc-700"
                            />
                          ) : (
                            <div className="w-24 h-14 bg-zinc-800 border-2 border-zinc-700 flex items-center justify-center">
                              <FilmIcon className="w-6 h-6 text-zinc-600" />
                            </div>
                          )}
                        </td>
                        <td className="px-6 py-4">
                          <Link
                            to={`/player/${video.video_id}`}
                            className="text-white hover:text-[#ccff00] font-bold uppercase tracking-wide transition-colors duration-200"
                          >
                            {video.title}
                          </Link>
                        </td>
                        <td className="px-6 py-4 text-sm text-zinc-400 font-mono">
                          <span className="truncate max-w-xs block" title={video.file_path}>
                            {video.file_path?.split('/').pop() || '-'}
                          </span>
                        </td>
                        <td className="px-6 py-4 whitespace-nowrap text-sm text-zinc-400 font-mono">
                          {formatBytes(video.file_size)}
                        </td>
                        <td className="px-6 py-4 whitespace-nowrap text-sm text-zinc-400 font-mono">
                          {formatDuration(video.duration)}
                        </td>
                        <td className="px-6 py-4 whitespace-nowrap text-sm text-zinc-400 font-mono">
                          {video.view_count || 0}
                        </td>
                        <td className="px-6 py-4 whitespace-nowrap text-sm text-zinc-400 font-mono">
                          {new Date(video.upload_date).toLocaleDateString('ko-KR')}
                        </td>
                        <td className="px-6 py-4 whitespace-nowrap text-right text-sm font-medium">
                          <button
                            onClick={() => handleDeleteVideo(video)}
                            className="p-2 border border-zinc-700 text-zinc-400 hover:text-red-400 hover:border-red-500 transition-all"
                            title="영상 삭제"
                          >
                            <TrashIcon className="w-4 h-4" />
                          </button>
                        </td>
                      </tr>
                    ))}
                  </tbody>
                </table>

                {filteredVideos.length === 0 && (
                  <div className="text-center py-12">
                    <p className="text-zinc-500 uppercase tracking-wider text-sm">영상이 없습니다.</p>
                  </div>
                )}
              </div>
            </div>
          )}

          {/* 안내 메시지 */}
          <div className="mt-6 bg-yellow-950/20 border-l-4 border-yellow-600 px-6 py-4">
            <div className="flex items-start">
              <ExclamationTriangleIcon className="w-5 h-5 text-yellow-500 mt-0.5 mr-3 flex-shrink-0" />
              <div className="text-sm text-yellow-400">
                <p className="font-bold uppercase tracking-wider mb-2">중요 안내</p>
                <ul className="list-disc list-inside space-y-1 text-yellow-300/80">
                  <li>영상 삭제 시 DB, 비디오 파일, 썸네일이 모두 삭제됩니다.</li>
                  <li>삭제된 영상은 복구할 수 없으니 신중하게 진행하세요.</li>
                  <li>폴더 스캔은 videos 폴더의 파일을 DB에 등록합니다.</li>
                </ul>
              </div>
            </div>
          </div>
        </div>
      </div>

      {/* 확인 모달 */}
      {showConfirmModal && (
        <ConfirmModal
          title="영상 삭제"
          message={`정말 "${selectedVideo?.title}" 영상을 삭제하시겠습니까?\n\nDB, 비디오 파일, 썸네일이 모두 삭제되며 복구할 수 없습니다.`}
          confirmText="삭제"
          danger={true}
          onConfirm={handleConfirmDelete}
          onCancel={() => setShowConfirmModal(false)}
        />
      )}
    </div>
  );
};

export default AdminVideos;
