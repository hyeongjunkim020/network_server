import { useState, useEffect } from 'react';
import { Link } from 'react-router-dom';
import AdminNav from './AdminNav';
import {
  UsersIcon,
  FilmIcon,
  ServerIcon,
  ChartBarIcon,
  ArrowUpIcon,
  ArrowDownIcon
} from '@heroicons/react/24/outline';
import adminAPI from '../../services/adminAPI';

/**
 * 관리자 대시보드 메인 페이지
 * 시스템 통계와 빠른 액세스 제공
 */
const AdminDashboard = () => {
  const [stats, setStats] = useState(null);
  const [loading, setLoading] = useState(true);
  const [error, setError] = useState(null);

  useEffect(() => {
    fetchStats();
  }, []);

  const fetchStats = async () => {
    try {
      setLoading(true);
      const data = await adminAPI.getSystemStats();
      setStats(data.stats);
    } catch (err) {
      console.error('Failed to fetch stats:', err);
      setError('통계를 불러오는데 실패했습니다.');
    } finally {
      setLoading(false);
    }
  };

  const formatBytes = (bytes) => {
    if (bytes === 0) return '0 Bytes';
    const k = 1024;
    const sizes = ['Bytes', 'KB', 'MB', 'GB', 'TB'];
    const i = Math.floor(Math.log(bytes) / Math.log(k));
    return parseFloat((bytes / Math.pow(k, i)).toFixed(2)) + ' ' + sizes[i];
  };

  const statCards = [
    {
      title: '전체 사용자',
      value: stats?.total_users || 0,
      icon: UsersIcon,
      color: 'bg-blue-600',
      link: '/admin/users',
      subtitle: `관리자: ${stats?.admin_users || 0}명`
    },
    {
      title: '전체 영상',
      value: stats?.total_videos || 0,
      icon: FilmIcon,
      color: 'bg-green-600',
      link: '/admin/videos',
      subtitle: `총 용량: ${formatBytes(stats?.total_storage || 0)}`
    },
    {
      title: '전체 조회수',
      value: stats?.total_views || 0,
      icon: ChartBarIcon,
      color: 'bg-purple-600',
      link: null,
      subtitle: '누적 조회수'
    },
    {
      title: '활성 세션',
      value: stats?.active_sessions || 0,
      icon: ServerIcon,
      color: 'bg-orange-600',
      link: null,
      subtitle: '현재 접속중'
    }
  ];

  const quickActions = [
    {
      title: '사용자 추가',
      description: '새로운 사용자를 시스템에 등록합니다',
      link: '/admin/users',
      icon: UsersIcon,
      color: 'text-blue-400'
    },
    {
      title: '영상 스캔',
      description: '폴더에서 새 영상을 찾아 등록합니다',
      link: '/admin/videos',
      icon: FilmIcon,
      color: 'text-green-400'
    },
    {
      title: '시스템 상태',
      description: '서버 상태와 성능을 모니터링합니다',
      link: '#',
      icon: ServerIcon,
      color: 'text-purple-400'
    }
  ];

  return (
    <div className="min-h-screen bg-[#050505]">
      <AdminNav />

      {/* 메인 컨텐츠 */}
      <div className="pt-20 px-4 pb-8">
        <div className="max-w-7xl mx-auto">
          {/* 헤더 */}
          <div className="mb-12">
            <h1 className="font-daegu text-5xl md:text-7xl font-black text-white tracking-tighter mb-3 leading-none">
              관리자 대시보드
            </h1>
            <div className="h-1.5 w-32 bg-[#ccff00] shadow-[0_0_20px_rgba(204,255,0,0.5)] mb-4"></div>
            <p className="text-zinc-500 text-sm uppercase tracking-widest mb-2">
              Admin Dashboard
            </p>
            <p className="text-zinc-400">시스템 상태와 통계를 한눈에 확인하세요</p>
          </div>

          {/* 통계 카드 */}
          {loading ? (
            <div className="grid grid-cols-1 md:grid-cols-2 lg:grid-cols-4 gap-6 mb-8">
              {[1, 2, 3, 4].map((i) => (
                <div key={i} className="bg-zinc-900 border-2 border-zinc-800 p-6 animate-pulse">
                  <div className="h-12 bg-zinc-800 mb-4"></div>
                  <div className="h-8 bg-zinc-800 mb-2"></div>
                  <div className="h-4 bg-zinc-800 w-2/3"></div>
                </div>
              ))}
            </div>
          ) : error ? (
            <div className="bg-red-950/50 border-l-4 border-red-500 px-6 py-4 mb-8">
              <p className="text-red-300">{error}</p>
            </div>
          ) : (
            <div className="grid grid-cols-1 md:grid-cols-2 lg:grid-cols-4 gap-6 mb-8">
              {statCards.map((card, index) => {
                const Icon = card.icon;
                const CardWrapper = card.link ? Link : 'div';

                return (
                  <CardWrapper
                    key={index}
                    to={card.link || '#'}
                    className={`bg-zinc-900 border-2 border-zinc-800 p-6 transition-all duration-300 hover:border-[#ccff00] hover:shadow-[0_0_20px_rgba(204,255,0,0.3)] ${
                      card.link ? 'cursor-pointer hover:scale-105' : ''
                    }`}
                  >
                    <div className="flex items-start justify-between mb-4">
                      <div className="p-3 bg-[#ccff00]/10 border border-[#ccff00]/30">
                        <Icon className="w-6 h-6 text-[#ccff00]" />
                      </div>
                      {index === 0 && (
                        <span className="text-[#ccff00] text-xs">
                          <ArrowUpIcon className="w-4 h-4" />
                        </span>
                      )}
                    </div>
                    <div>
                      <p className="text-zinc-500 text-xs uppercase tracking-wider mb-2">{card.title}</p>
                      <p className="text-3xl font-black text-white mb-1">
                        {card.value.toLocaleString()}
                      </p>
                      <p className="text-zinc-600 text-xs">{card.subtitle}</p>
                    </div>
                  </CardWrapper>
                );
              })}
            </div>
          )}

          {/* 빠른 액세스 */}
          <div className="mb-8">
            <h2 className="text-2xl font-bold text-white mb-6 uppercase tracking-wider">빠른 작업</h2>
            <div className="grid grid-cols-1 md:grid-cols-3 gap-6">
              {quickActions.map((action, index) => {
                const Icon = action.icon;

                return (
                  <Link
                    key={index}
                    to={action.link}
                    className="bg-zinc-900 border-2 border-zinc-800 p-6 transition-all duration-300 hover:border-[#ccff00] hover:shadow-[0_0_20px_rgba(204,255,0,0.3)] hover:scale-105 group"
                  >
                    <div className="flex items-center mb-4">
                      <div className="p-2 bg-[#ccff00]/10 border border-[#ccff00]/30 mr-3">
                        <Icon className="w-8 h-8 text-[#ccff00]" />
                      </div>
                      <h3 className="text-white font-bold text-lg uppercase tracking-wide">
                        {action.title}
                      </h3>
                    </div>
                    <p className="text-zinc-500 text-sm">{action.description}</p>
                  </Link>
                );
              })}
            </div>
          </div>

          {/* 최근 활동 */}
          <div className="bg-zinc-900 border-2 border-zinc-800 p-6">
            <h2 className="text-2xl font-bold text-white mb-6 uppercase tracking-wider">최근 활동</h2>
            <div className="space-y-4">
              <div className="flex items-center border-l-2 border-[#ccff00] pl-4 py-2">
                <span className="w-32 text-zinc-500 text-sm font-mono">10분 전</span>
                <span className="text-zinc-300">새 사용자 등록: <span className="text-white font-medium">user123</span></span>
              </div>
              <div className="flex items-center border-l-2 border-zinc-700 pl-4 py-2">
                <span className="w-32 text-zinc-500 text-sm font-mono">1시간 전</span>
                <span className="text-zinc-300">영상 업로드: <span className="text-white font-medium">movie.mp4</span></span>
              </div>
              <div className="flex items-center border-l-2 border-zinc-700 pl-4 py-2">
                <span className="w-32 text-zinc-500 text-sm font-mono">3시간 전</span>
                <span className="text-zinc-300">시스템 스캔 완료: <span className="text-white font-medium">5개 영상 추가</span></span>
              </div>
            </div>
          </div>
        </div>
      </div>
    </div>
  );
};

export default AdminDashboard;