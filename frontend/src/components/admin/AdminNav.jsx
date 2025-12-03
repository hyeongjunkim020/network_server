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
      await fetch(`${import.meta.env.VITE_API_URL || 'http://localhost:19080'}/api/logout`, {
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
    <nav className="bg-black border-b border-gray-800 fixed w-full top-0 z-50">
      <div className="container mx-auto px-4">
        <div className="flex items-center justify-between h-16">
          {/* 로고와 네비게이션 */}
          <div className="flex items-center">
            <h1 className="text-red-600 text-2xl font-bold mr-8">
              ADMIN PANEL
            </h1>

            {/* 네비게이션 링크 */}
            <div className="flex space-x-1">
              {navItems.map((item) => {
                const Icon = item.icon;
                const active = isActive(item.path, item.exact);

                return (
                  <Link
                    key={item.path}
                    to={item.path}
                    className={`flex items-center px-4 py-2 rounded-md transition-colors duration-200 ${
                      active
                        ? 'bg-red-600 text-white'
                        : 'text-gray-400 hover:text-white hover:bg-gray-800'
                    }`}
                  >
                    <Icon className="w-5 h-5 mr-2" />
                    <span className="font-medium">{item.label}</span>
                  </Link>
                );
              })}
            </div>
          </div>

          {/* 오른쪽 메뉴 */}
          <div className="flex items-center space-x-4">
            {/* 사용자로 돌아가기 */}
            <Link
              to="/videos"
              className="flex items-center px-3 py-1.5 rounded-md text-gray-400 hover:text-white hover:bg-gray-800 transition-colors duration-200"
            >
              <ArrowLeftIcon className="w-4 h-4 mr-1.5" />
              <span className="text-sm">사용자 페이지</span>
            </Link>

            {/* 사용자 정보 */}
            <div className="flex items-center text-gray-400">
              <UserCircleIcon className="w-5 h-5 mr-2" />
              <span className="text-sm">{user.username}</span>
            </div>

            {/* 로그아웃 버튼 */}
            <button
              onClick={handleLogout}
              className="px-4 py-1.5 bg-red-600 text-white rounded-md hover:bg-red-700 transition-colors duration-200 text-sm font-medium"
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