// 인증 서비스 - HttpOnly Cookie 기반 JWT 인증
import axiosClient from './axiosClient';
import { stopQuicKeepalive } from './quicWarmup';

// 로그인
export const login = async (username, password) => {
  try {
    const response = await axiosClient.post('/api/login', {
      username,
      password,
    });

    const data = response.data;

    if (data.success) {
      // 사용자 정보를 sessionStorage에 저장 (JWT는 HttpOnly 쿠키로 자동 저장됨)
      sessionStorage.setItem('userId', data.userId);
      sessionStorage.setItem('username', username);
      sessionStorage.setItem('sessionId', data.sessionId);
      sessionStorage.setItem('isAdmin', data.isAdmin ? 'true' : 'false');

      // CSRF 토큰 저장 (일반 쿠키 또는 응답 본문에서)
      if (data.csrfToken) {
        console.log('[DEBUG] Login response csrfToken:', data.csrfToken);
        sessionStorage.setItem('csrfToken', data.csrfToken);
        console.log('[DEBUG] Stored csrfToken in sessionStorage:', sessionStorage.getItem('csrfToken'));
        console.log('[DEBUG] Current cookies after login:', document.cookie);
      }

      // 세션 만료 시간 저장 (서버 설정: 24시간)
      const expiryTime = Date.now() + (24 * 60 * 60 * 1000); // 24시간 후
      sessionStorage.setItem('sessionExpiry', expiryTime.toString());

      return { success: true, user: data };
    }

    return { success: false, message: data.message };
  } catch (error) {
    console.error('로그인 오류:', error);
    return {
      success: false,
      message: error.response?.data?.message || '서버에 연결할 수 없습니다'
    };
  }
};

// 로그아웃
export const logout = async () => {
  // QUIC Keepalive 중지
  stopQuicKeepalive();

  try {
    // 서버에 로그아웃 요청 (쿠키 삭제를 위해)
    await axiosClient.post('/api/logout');
  } catch (error) {
    // 로그아웃 API 실패해도 클라이언트 정리 진행
    console.error('로그아웃 API 오류:', error);
  }

  // 클라이언트 세션 정리
  sessionStorage.clear();
  window.location.href = '/';
};

// 인증 상태 확인 - sessionStorage 기반
export const isAuthenticated = () => {
  const userId = sessionStorage.getItem('userId');
  if (!userId) return false;

  // 세션 만료 확인
  const expiry = sessionStorage.getItem('sessionExpiry');
  if (expiry) {
    const now = Date.now();
    if (now >= parseInt(expiry)) {
      // 세션 만료
      sessionStorage.clear();
      return false;
    }
  }

  return true;
};

// 세션 유효성 확인 (백엔드 호출 없이 클라이언트 체크)
export const refreshTokenIfNeeded = async () => {
  const expiry = sessionStorage.getItem('sessionExpiry');
  if (!expiry) return false;

  const now = Date.now();
  if (now >= parseInt(expiry)) {
    // 세션 만료 시 로그아웃
    logout();
    return false;
  }

  return true;
};

// 관리자 권한 확인
export const isAdmin = () => {
  return sessionStorage.getItem('isAdmin') === 'true';
};

// 현재 사용자 정보 가져오기
export const getCurrentUser = () => {
  return {
    userId: sessionStorage.getItem('userId'),
    username: sessionStorage.getItem('username'),
    sessionId: sessionStorage.getItem('sessionId'),
    isAdmin: isAdmin(),
  };
};

// CSRF 토큰 가져오기
export const getCsrfToken = () => {
  return sessionStorage.getItem('csrfToken');
};
