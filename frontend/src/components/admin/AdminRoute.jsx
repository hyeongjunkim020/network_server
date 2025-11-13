import React from 'react';
import { Navigate } from 'react-router-dom';

/**
 * 관리자 전용 라우트 가드 컴포넌트
 * 관리자 권한이 없으면 비디오 목록으로 리다이렉트
 */
const AdminRoute = ({ children }) => {
  // localStorage에서 인증 정보 가져오기
  const token = localStorage.getItem('jwtToken');
  const isAdmin = localStorage.getItem('isAdmin') === 'true';
  const username = localStorage.getItem('username');

  if (!token) {
    // 로그인되지 않은 경우 로그인 페이지로
    return <Navigate to="/" replace />;
  }

  // 관리자 권한 확인
  if (!isAdmin) {
    // 관리자가 아닌 경우 비디오 목록으로
    console.warn('Admin access denied for user:', username);
    return <Navigate to="/videos" replace />;
  }

  // 관리자인 경우 자식 컴포넌트 렌더링
  return children;
};

export default AdminRoute;