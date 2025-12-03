import { Navigate } from 'react-router-dom';

/**
 * 관리자 전용 라우트 가드 컴포넌트
 * 관리자 권한이 없으면 비디오 목록으로 리다이렉트
 *
 * 보안 참고: 이 컴포넌트는 UX 목적으로 클라이언트 측에서 관리자 접근을 제어합니다.
 * 실제 보안 검증은 백엔드 API에서 JWT 토큰의 is_admin 클레임을 통해 수행됩니다.
 * 클라이언트 측 검증만으로는 보안이 보장되지 않습니다.
 */
const AdminRoute = ({ children }) => {
  // sessionStorage에서 인증 정보 가져오기 (HttpOnly 쿠키 기반 인증)
  const userId = sessionStorage.getItem('userId');
  const isAdmin = sessionStorage.getItem('isAdmin') === 'true';
  const username = sessionStorage.getItem('username');

  if (!userId) {
    // 로그인되지 않은 경우 로그인 페이지로
    return <Navigate to="/" replace />;
  }

  // 관리자 권한 확인 (UX용 - 실제 보안은 백엔드에서 수행)
  if (!isAdmin) {
    // 관리자가 아닌 경우 비디오 목록으로
    console.warn('Admin access denied for user:', username);
    return <Navigate to="/videos" replace />;
  }

  // 관리자인 경우 자식 컴포넌트 렌더링
  return children;
};

export default AdminRoute;
