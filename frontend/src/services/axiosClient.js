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

// 요청 인터셉터 - CSRF 토큰 추가
axiosClient.interceptors.request.use(
  (config) => {
    const csrfToken = sessionStorage.getItem('csrfToken');
    if (csrfToken) {
      config.headers['X-CSRF-Token'] = csrfToken;
    }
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
