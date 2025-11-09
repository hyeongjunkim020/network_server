// API 서비스 레이어
import axios from 'axios';
import CONFIG from '../config';

// Axios 인스턴스 생성
const api = axios.create({
  baseURL: CONFIG.API_ENDPOINT,
  timeout: CONFIG.API_TIMEOUT,
  headers: {
    'Content-Type': 'application/json',
  },
});

// 요청 인터셉터 - 모든 요청에 JWT 토큰 추가
api.interceptors.request.use(
  (config) => {
    const token = localStorage.getItem('jwtToken');
    if (token) {
      config.headers.Authorization = `Bearer ${token}`;
    }
    return config;
  },
  (error) => {
    return Promise.reject(error);
  }
);

// 응답 인터셉터 - 인증 오류 처리
api.interceptors.response.use(
  (response) => response,
  (error) => {
    if (error.response?.status === 401) {
      // 인증 실패 시 로그아웃
      localStorage.clear();
      window.location.href = '/';
    }
    return Promise.reject(error);
  }
);

// 비디오 API
export const videoAPI = {
  // 전체 비디오 목록 조회
  getVideos: () => api.get('/videos'),

  // 특정 비디오 정보 조회
  getVideo: (id) => api.get(`/video/${id}`),

  // 비디오 제목 변경
  renameVideo: (id, title) => api.put(`/video/${id}/rename`, { title }),

  // 비디오 삭제
  deleteVideo: (id) => api.delete(`/video/${id}`),
};

// 시청 이력 API
export const watchHistoryAPI = {
  // 사용자 시청 이력 조회
  getHistory: (userId) => api.get(`/watch-history/${userId}`),

  // 시청 위치 저장
  savePosition: (userId, videoId, position) =>
    api.post('/watch-history', { userId, videoId, position }),
};

// 추천 API
export const recommendationAPI = {
  // 사용자 맞춤 추천 영상
  getRecommendations: (userId) => api.get(`/recommendations/${userId}`),
};

// 파일 API
export const fileAPI = {
  // 파일 목록 조회
  listFiles: (path = 'public') => api.get('/files', { params: { path } }),

  // 파일 통계
  getStats: () => api.get('/files/stats'),
};

// 업로드 API
export const uploadAPI = {
  // 파일 업로드
  uploadFile: (file, onProgress) => {
    const formData = new FormData();
    formData.append('video', file);

    return api.post('/upload', formData, {
      headers: {
        'Content-Type': 'multipart/form-data',
      },
      onUploadProgress: (progressEvent) => {
        const percentCompleted = Math.round(
          (progressEvent.loaded * 100) / progressEvent.total
        );
        onProgress && onProgress(percentCompleted);
      },
    });
  },

  // YouTube 다운로드 및 업로드
  uploadYouTube: (url, onProgress) => {
    return api.post('/upload/youtube', { url }, {
      onDownloadProgress: (progressEvent) => {
        const percentCompleted = Math.round(
          (progressEvent.loaded * 100) / progressEvent.total
        );
        onProgress && onProgress(percentCompleted);
      },
    });
  },
};

export default api;
