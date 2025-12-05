// API 서비스 레이어 - HttpOnly Cookie 기반 인증
import axiosClient from './axiosClient';

// AbortController 관리 - 비디오 요청별 독립 관리
const videoAbortControllers = new Map();

// 특정 비디오 요청 취소 함수
export const cancelVideoRequest = (videoId = 'default') => {
  const controller = videoAbortControllers.get(videoId);
  if (controller) {
    controller.abort();
    videoAbortControllers.delete(videoId);
  }
};

// 모든 비디오 요청 취소 (컴포넌트 언마운트 시)
export const cancelAllVideoRequests = () => {
  videoAbortControllers.forEach((controller) => controller.abort());
  videoAbortControllers.clear();
};

// AbortController 생성 (videoId별 독립 관리)
const createVideoAbortController = (videoId = 'default') => {
  cancelVideoRequest(videoId);  // 같은 ID의 이전 요청만 취소
  const controller = new AbortController();
  videoAbortControllers.set(videoId, controller);
  return controller.signal;
};

// 비디오 API
export const videoAPI = {
  // 전체 비디오 목록 조회
  getVideos: () => axiosClient.get('/api/videos'),

  // 특정 비디오 정보 조회 (AbortController 적용 - videoId별 독립 관리)
  getVideoInfo: (id) => axiosClient.post('/api/video/info', { videoId: Number(id) }, {
    signal: createVideoAbortController(id)
  }),
  // getVideoInfo 별칭 (동일 기능)
  get getVideo() { return this.getVideoInfo; },

  // 비디오 제목 변경
  renameVideo: (id, newTitle) =>
    axiosClient.put('/api/video/rename', {
      videoId: Number(id),
      newTitle,
    }),

  // 비디오 삭제
  deleteVideo: (id) =>
    axiosClient.delete('/api/video/delete', {
      data: { videoId: Number(id) },
    }),

  // 비디오 진행률 가져오기
  getProgress: (id) => axiosClient.get(`/api/videos/${id}/progress`),

  // 비디오 진행률 저장
  saveProgress: (id, position) => axiosClient.post(`/api/videos/${id}/progress`, { position }),
};

// 시청 이력 API
export const watchHistoryAPI = {
  // 시청 이력 조회
  getHistory: () => axiosClient.get('/api/watch/history'),

  // 시청 위치 저장
  savePosition: (videoId, position) =>
    axiosClient.post('/api/watch/save', {
      videoId: Number(videoId),
      position,
    }),

  // 이어보기 목록 조회
  getContinueWatching: () => axiosClient.get('/api/continue-watching'),

  // 전체 시청 기록
  getFullHistory: () => axiosClient.get('/api/history'),
};

// 업로드 API
export const uploadAPI = {
  // 파일 업로드
  uploadFile: (file, onProgress) => {
    const formData = new FormData();
    formData.append('video', file);

    return axiosClient.post('/api/upload', formData, {
      timeout: 0, // 대용량 파일 업로드를 위해 타임아웃 비활성화
      headers: {
        'Content-Type': undefined  // FormData 사용 시 브라우저가 자동으로 multipart/form-data + boundary 설정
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
  listFiles: (path) => axiosClient.get('/api/files', { params: { path } }),

  // 파일 통계 조회
  getStats: () => axiosClient.get('/api/files/stats'),
};

export default axiosClient;
