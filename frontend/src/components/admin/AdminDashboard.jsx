import React, { useState, useEffect } from 'react';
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
    <div className="min-h-screen bg-gray-900">
      <AdminNav />

      {/* 메인 컨텐츠 */}
      <div className="pt-20 px-4 pb-8">
        <div className="container mx-auto">
          {/* 헤더 */}
          <div className="mb-8">
            <h1 className="text-3xl font-bold text-white mb-2">관리자 대시보드</h1>
            <p className="text-gray-400">시스템 상태와 통계를 한눈에 확인하세요</p>
          </div>

          {/* 통계 카드 */}
          {loading ? (
            <div className="grid grid-cols-1 md:grid-cols-2 lg:grid-cols-4 gap-6 mb-8">
              {[1, 2, 3, 4].map((i) => (
                <div key={i} className="bg-gray-800 rounded-lg p-6 animate-pulse">
                  <div className="h-12 bg-gray-700 rounded mb-4"></div>
                  <div className="h-8 bg-gray-700 rounded mb-2"></div>
                  <div className="h-4 bg-gray-700 rounded w-2/3"></div>
                </div>
              ))}
            </div>
          ) : error ? (
            <div className="bg-red-900/20 border border-red-600 rounded-lg p-4 mb-8">
              <p className="text-red-400">{error}</p>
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
                    className={`bg-gray-800 rounded-lg p-6 border border-gray-700 hover:border-gray-600 transition-all duration-200 ${
                      card.link ? 'cursor-pointer hover:transform hover:scale-105' : ''
                    }`}
                  >
                    <div className="flex items-start justify-between mb-4">
                      <div className={`p-3 rounded-lg ${card.color}`}>
                        <Icon className="w-6 h-6 text-white" />
                      </div>
                      {index === 0 && (
                        <span className="text-green-400 text-xs">
                          <ArrowUpIcon className="w-4 h-4" />
                        </span>
                      )}
                    </div>
                    <div>
                      <p className="text-gray-400 text-sm mb-1">{card.title}</p>
                      <p className="text-3xl font-bold text-white mb-1">
                        {card.value.toLocaleString()}
                      </p>
                      <p className="text-gray-500 text-xs">{card.subtitle}</p>
                    </div>
                  </CardWrapper>
                );
              })}
            </div>
          )}

          {/* 빠른 액세스 */}
          <div className="mb-8">
            <h2 className="text-xl font-semibold text-white mb-4">빠른 작업</h2>
            <div className="grid grid-cols-1 md:grid-cols-3 gap-4">
              {quickActions.map((action, index) => {
                const Icon = action.icon;

                return (
                  <Link
                    key={index}
                    to={action.link}
                    className="bg-gray-800 rounded-lg p-6 border border-gray-700 hover:border-gray-600 hover:bg-gray-750 transition-all duration-200 group"
                  >
                    <div className="flex items-center mb-3">
                      <Icon className={`w-8 h-8 ${action.color} mr-3`} />
                      <h3 className="text-white font-semibold text-lg">
                        {action.title}
                      </h3>
                    </div>
                    <p className="text-gray-400 text-sm">{action.description}</p>
                  </Link>
                );
              })}
            </div>
          </div>

          {/* 최근 활동 */}
          <div className="bg-gray-800 rounded-lg p-6 border border-gray-700">
            <h2 className="text-xl font-semibold text-white mb-4">최근 활동</h2>
            <div className="space-y-3">
              <div className="flex items-center text-gray-400">
                <span className="w-32 text-sm">10분 전</span>
                <span className="text-white">새 사용자 등록: user123</span>
              </div>
              <div className="flex items-center text-gray-400">
                <span className="w-32 text-sm">1시간 전</span>
                <span className="text-white">영상 업로드: movie.mp4</span>
              </div>
              <div className="flex items-center text-gray-400">
                <span className="w-32 text-sm">3시간 전</span>
                <span className="text-white">시스템 스캔 완료: 5개 영상 추가</span>
              </div>
            </div>
          </div>
        </div>
      </div>
    </div>
  );
};

export default AdminDashboard;