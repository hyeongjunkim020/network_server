import axios from 'axios';
import CONFIG from '../config';

/**
 * 관리자 API 서비스
 * 모든 관리자 전용 API 호출을 관리
 */
class AdminAPI {
  constructor() {
    // Axios 인스턴스 생성
    this.api = axios.create({
      baseURL: CONFIG.API_BASE_URL,
      timeout: CONFIG.API_TIMEOUT,
      headers: {
        'Content-Type': 'application/json'
      }
    });

    // 요청 인터셉터 - 토큰 자동 추가
    this.api.interceptors.request.use(
      (config) => {
        const token = localStorage.getItem('jwtToken');
        if (token) {
          config.headers.Authorization = `Bearer ${token}`;
        }
        return config;
      },
      (error) => Promise.reject(error)
    );

    // 응답 인터셉터 - 401 처리
    this.api.interceptors.response.use(
      (response) => response,
      (error) => {
        if (error.response?.status === 401) {
          // 인증 실패 시 로그인 페이지로
          localStorage.clear();
          window.location.href = '/';
        } else if (error.response?.status === 403) {
          // 권한 없음
          console.error('Admin access denied');
          window.location.href = '/videos';
        }
        return Promise.reject(error);
      }
    );
  }

  // ============================================
  // 사용자 관리 API
  // ============================================

  /**
   * 모든 사용자 목록 가져오기
   */
  async getAllUsers() {
    const response = await this.api.get('/api/admin/users');
    return response.data;
  }

  /**
   * 새 사용자 추가
   */
  async addUser(userData) {
    const response = await this.api.post('/api/admin/users', userData);
    return response.data;
  }

  /**
   * 사용자 삭제
   */
  async deleteUser(userId) {
    const response = await this.api.delete(`/api/admin/users/${userId}`);
    return response.data;
  }

  /**
   * 사용자 관리자 권한 업데이트
   */
  async updateUserAdminStatus(userId, isAdmin) {
    const response = await this.api.put(`/api/admin/users/${userId}/admin`, {
      is_admin: isAdmin ? 'true' : 'false'
    });
    return response.data;
  }

  /**
   * 사용자 비밀번호 재설정
   */
  async resetUserPassword(userId, newPassword) {
    const response = await this.api.put(`/api/admin/users/${userId}/password`, {
      password: newPassword
    });
    return response.data;
  }

  // ============================================
  // 영상 관리 API
  // ============================================

  /**
   * 관리자용 상세 영상 목록
   */
  async getAllVideos() {
    const response = await this.api.get('/api/admin/videos');
    return response.data;
  }

  /**
   * 영상 DB에서 삭제
   */
  async deleteVideo(videoId) {
    const response = await this.api.delete(`/api/admin/videos/${videoId}`);
    return response.data;
  }

  /**
   * 영상 폴더 스캔
   */
  async scanVideos() {
    const response = await this.api.post('/api/admin/videos/scan');
    return response.data;
  }

  /**
   * 영상 업로드 (multipart/form-data)
   */
  async uploadVideo(file, onProgress) {
    const formData = new FormData();
    formData.append('video', file);

    const response = await this.api.post('/api/upload', formData, {
      headers: {
        'Content-Type': 'multipart/form-data'
      },
      onUploadProgress: (progressEvent) => {
        if (onProgress) {
          const percentCompleted = Math.round(
            (progressEvent.loaded * 100) / progressEvent.total
          );
          onProgress(percentCompleted);
        }
      }
    });
    return response.data;
  }

  // ============================================
  // 통계 API
  // ============================================

  /**
   * 시스템 통계 가져오기
   */
  async getSystemStats() {
    const response = await this.api.get('/api/admin/stats');
    return response.data;
  }
}

// 싱글톤 인스턴스 생성 및 내보내기
const adminAPI = new AdminAPI();
export default adminAPI;