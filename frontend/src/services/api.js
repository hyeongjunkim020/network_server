// API 서비스 레이어
import axios from 'axios';
import CONFIG from '../config';

// AbortController 관리 - 비디오 요청 취소용
let videoAbortController = null;

// 비디오 요청 취소 함수 (컴포넌트 언마운트 시 호출)
export const cancelVideoRequest = () => {
  if (videoAbortController) {
    videoAbortController.abort();
    videoAbortController = null;
    console.log('[API] 비디오 요청 취소됨');
  }
};

// 새 AbortController 생성 (기존 요청 취소 후)
const createVideoAbortController = () => {
  cancelVideoRequest();  // 이전 요청 취소
  videoAbortController = new AbortController();
  return videoAbortController.signal;
};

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
  getVideos: () => api.get('/api/videos'),

  // 특정 비디오 정보 조회 (AbortController 적용)
  getVideoInfo: (id) => api.post('/api/video/info', { videoId: Number(id) }, {
    signal: createVideoAbortController()
  }),
  getVideo: (id) => api.post('/api/video/info', { videoId: Number(id) }, {
    signal: createVideoAbortController()
  }), // getVideoInfo 별칭 (AbortController 적용)

  // 비디오 제목 변경
  renameVideo: (id, newTitle) =>
    api.put('/api/video/rename', {
      videoId: Number(id),
      newTitle,
    }),

  // 비디오 삭제
  deleteVideo: (id) =>
    api.delete('/api/video/delete', {
      data: { videoId: Number(id) },
    }),

  // 비디오 진행률 가져오기
  getProgress: (id) => api.get(`/api/videos/${id}/progress`),

  // 비디오 진행률 저장
  saveProgress: (id, position) => api.post(`/api/videos/${id}/progress`, { position }),
};

// 시청 이력 API
export const watchHistoryAPI = {
  // 시청 이력 조회
  getHistory: () => api.get('/api/watch/history'),

  // 시청 위치 저장
  savePosition: (videoId, position) =>
    api.post('/api/watch/save', {
      videoId: Number(videoId),
      position,
    }),

  // 이어보기 목록 조회
  getContinueWatching: () => api.get('/api/continue-watching'),

  // 전체 시청 기록
  getFullHistory: () => api.get('/api/history'),
};

// 업로드 API
export const uploadAPI = {
  // 파일 업로드
  uploadFile: (file, onProgress) => {
    const formData = new FormData();
    formData.append('video', file);

    return api.post('/api/upload', formData, {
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
};

// 파일 관리 API
export const fileAPI = {
  // 파일 목록 조회
  listFiles: (path) => api.get('/api/files', { params: { path } }),

  // 파일 통계 조회
  getStats: () => api.get('/api/files/stats'),
};

export default api;
