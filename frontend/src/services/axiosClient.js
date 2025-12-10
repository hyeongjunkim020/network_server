// 공통 Axios 클라이언트 - 단일 인스턴스로 모든 API 호출 관리
import axios from 'axios';
import CONFIG from '../config';

// Axios 인스턴스 생성 - HttpOnly 쿠키 자동 전송
const axiosClient = axios.create({
  baseURL: CONFIG.API_BASE_URL,
  timeout: CONFIG.API_TIMEOUT,
  withCredentials: true,  // HttpOnly 쿠키 자동 전송
  headers: {
    'Content-Type': 'application/json'
  }
});

// CSRF 토큰 읽기 (sessionStorage 우선, 쿠키 fallback)
// Cross-origin 환경에서는 document.cookie로 API 응답 쿠키 접근 불가
// auth.js에서 로그인 응답의 csrfToken을 sessionStorage에 저장함
function getCsrfToken() {
  // 1차: sessionStorage (cross-origin 환경, auth.js에서 저장됨)
  const stored = sessionStorage.getItem('csrfToken');
  if (stored) return stored;

  // 2차: 쿠키 (same-origin 환경 fallback)
  const match = document.cookie.match(/csrf_token=([^;]+)/);
  return match ? match[1] : null;
}

// 요청 인터셉터 - CSRF 토큰 추가 + 디버깅
axiosClient.interceptors.request.use(
  (config) => {
    const csrfToken = getCsrfToken();

    // DEBUG: CSRF 토큰 디버깅
    console.log('[DEBUG] CSRF Token from sessionStorage:', sessionStorage.getItem('csrfToken'));
    console.log('[DEBUG] All cookies:', document.cookie);
    console.log('[DEBUG] getCsrfToken() result:', csrfToken);

    if (csrfToken) {
      config.headers['X-CSRF-Token'] = csrfToken;
    }
    console.log('[DEBUG] Request URL:', config.url);
    console.log('[DEBUG] X-CSRF-Token header:', config.headers['X-CSRF-Token']);
    return config;
  },
  (error) => Promise.reject(error)
);

// 응답 인터셉터 - 인증 오류 처리
axiosClient.interceptors.response.use(
  (response) => response,
  (error) => {
    if (error.response?.status === 401) {
      // 인증 실패 시 세션 정리 및 로그인 페이지로 이동
      sessionStorage.clear();
      window.location.href = '/';
    }
    return Promise.reject(error);
  }
);

export default axiosClient;
