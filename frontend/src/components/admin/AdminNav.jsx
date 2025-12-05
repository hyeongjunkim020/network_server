import { Link, useLocation, useNavigate } from 'react-router-dom';
import {
  UsersIcon,
  FilmIcon,
  ChartBarIcon,
  ArrowLeftIcon,
  UserCircleIcon
} from '@heroicons/react/24/outline';

/**
 * 관리자 페이지 네비게이션 바
 */
const AdminNav = () => {
  const location = useLocation();
  const navigate = useNavigate();
  // sessionStorage에서 사용자 정보 가져오기 (HttpOnly 쿠키 기반 인증)
  const user = {
    username: sessionStorage.getItem('username') || '',
    isAdmin: sessionStorage.getItem('isAdmin') === 'true'
  };

  const navItems = [
    { path: '/admin', label: '대시보드', icon: ChartBarIcon, exact: true },
    { path: '/admin/users', label: '사용자 관리', icon: UsersIcon },
    { path: '/admin/videos', label: '영상 관리', icon: FilmIcon },
  ];

  const isActive = (path, exact = false) => {
    if (exact) {
      return location.pathname === path;
    }
    return location.pathname.startsWith(path);
  };

  const handleLogout = async () => {
    try {
      // 서버에 로그아웃 요청 (쿠키 삭제)
      await fetch(`${import.meta.env.VITE_API_URL || 'http://localhost:3009'}/api/logout`, {
        method: 'POST',
        credentials: 'include'
      });
    } catch (error) {
      console.error('로그아웃 API 오류:', error);
    }
    // 클라이언트 세션 정리
    sessionStorage.clear();
    navigate('/');
  };

  return (
    <nav className="bg-[#050505]/95 backdrop-blur-sm border-b-2 border-zinc-800 fixed w-full top-0 z-50">
      <div className="max-w-7xl mx-auto px-4">
        <div className="flex items-center justify-between h-16">
          {/* 로고와 네비게이션 */}
          <div className="flex items-center">
            <h1 className="font-daegu text-[#ccff00] text-2xl md:text-3xl font-black tracking-tighter mr-8">
              HOFLEX ADMIN
            </h1>

            {/* 네비게이션 링크 */}
            <div className="flex space-x-2">
              {navItems.map((item) => {
                const Icon = item.icon;
                const active = isActive(item.path, item.exact);

                return (
                  <Link
                    key={item.path}
                    to={item.path}
                    className={`flex items-center px-4 py-2 transition-all duration-200 uppercase tracking-widest text-xs font-bold ${
                      active
                        ? 'font-daegu bg-[#ccff00] text-black shadow-[0_0_20px_rgba(204,255,0,0.4)]'
                        : 'text-zinc-400 hover:text-white border-2 border-zinc-700 hover:border-[#ccff00] hover:shadow-[0_0_15px_rgba(204,255,0,0.2)]'
                    }`}
                  >
                    <Icon className="w-4 h-4 mr-2" />
                    <span>{item.label}</span>
                  </Link>
                );
              })}
            </div>
          </div>

          {/* 오른쪽 메뉴 */}
          <div className="flex items-center space-x-3">
            {/* 사용자로 돌아가기 */}
            <Link
              to="/videos"
              className="flex items-center px-3 py-2 border-2 border-zinc-700 text-zinc-400 hover:text-white hover:border-[#ccff00] hover:shadow-[0_0_15px_rgba(204,255,0,0.2)] transition-all text-xs uppercase tracking-widest"
            >
              <ArrowLeftIcon className="w-4 h-4 mr-1.5" />
              <span>사용자 페이지</span>
            </Link>

            {/* 사용자 정보 */}
            <div className="flex items-center text-zinc-500">
              <UserCircleIcon className="w-5 h-5 mr-2" />
              <span className="text-sm font-bold">{user.username}</span>
            </div>

            {/* 로그아웃 버튼 */}
            <button
              onClick={handleLogout}
              className="px-4 py-2 border-2 border-zinc-700 text-zinc-400 hover:text-white hover:border-[#ccff00] hover:shadow-[0_0_15px_rgba(204,255,0,0.2)] transition-all text-xs uppercase tracking-widest"
            >
              로그아웃
            </button>
          </div>
        </div>
      </div>
    </nav>
  );
};

export default AdminNav;