import axiosClient from './axiosClient';

/**
 * 관리자 API 서비스
 * 모든 관리자 전용 API 호출을 관리
 * 공통 axiosClient를 사용하여 중복 제거
 */
class AdminAPI {
  constructor() {
    // 공통 axiosClient 사용
    // CSRF 토큰, 401 처리는 axiosClient에서 자동 처리
    // 403 처리만 개별 메서드에서 수행
  }

  // 403 에러 처리 헬퍼
  handle403(error) {
    if (error.response?.status === 403) {
      console.error('Admin access denied');
      window.location.href = '/videos';
    }
    throw error;
  }

  // ============================================
  // 사용자 관리 API
  // ============================================

  /**
   * 모든 사용자 목록 가져오기
   */
  async getAllUsers() {
    try {
      const response = await axiosClient.get('/api/admin/users');
      return response.data;
    } catch (error) {
      this.handle403(error);
    }
  }

  /**
   * 새 사용자 추가
   */
  async addUser(userData) {
    try {
      // 백엔드는 is_admin을 문자열로 파싱하므로 변환 필요
      const payload = {
        ...userData,
        is_admin: userData.is_admin ? 'true' : 'false'
      };
      const response = await axiosClient.post('/api/admin/users', payload);
      return response.data;
    } catch (error) {
      this.handle403(error);
    }
  }

  /**
   * 사용자 삭제
   */
  async deleteUser(userId) {
    try {
      const response = await axiosClient.delete(`/api/admin/users/${userId}`);
      return response.data;
    } catch (error) {
      this.handle403(error);
    }
  }

  /**
   * 사용자 관리자 권한 업데이트
   */
  async updateUserAdminStatus(userId, isAdmin) {
    try {
      const response = await axiosClient.put(`/api/admin/users/${userId}/admin`, {
        is_admin: isAdmin ? 'true' : 'false'
      });
      return response.data;
    } catch (error) {
      this.handle403(error);
    }
  }

  /**
   * 사용자 비밀번호 재설정
   */
  async resetUserPassword(userId, newPassword) {
    try {
      const response = await axiosClient.put(`/api/admin/users/${userId}/password`, {
        password: newPassword
      });
      return response.data;
    } catch (error) {
      this.handle403(error);
    }
  }

  // ============================================
  // 영상 관리 API
  // ============================================

  /**
   * 관리자용 상세 영상 목록
   */
  async getAllVideos() {
    try {
      const response = await axiosClient.get('/api/admin/videos');
      return response.data;
    } catch (error) {
      this.handle403(error);
    }
  }

  /**
   * 영상 DB에서 삭제
   */
  async deleteVideo(videoId) {
    try {
      const response = await axiosClient.delete(`/api/admin/videos/${videoId}`);
      return response.data;
    } catch (error) {
      this.handle403(error);
    }
  }

  /**
   * 영상 폴더 스캔
   */
  async scanVideos() {
    try {
      const response = await axiosClient.post('/api/admin/videos/scan');
      return response.data;
    } catch (error) {
      this.handle403(error);
    }
  }

  /**
   * 영상 업로드 (multipart/form-data)
   */
  async uploadVideo(file, onProgress) {
    try {
      const formData = new FormData();
      formData.append('video', file);

      const response = await axiosClient.post('/api/upload', formData, {
        timeout: 0, // 대용량 파일 업로드를 위해 타임아웃 비활성화
        headers: {
          'Content-Type': undefined  // FormData 사용 시 브라우저가 자동으로 multipart/form-data + boundary 설정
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
    } catch (error) {
      this.handle403(error);
    }
  }

  // ============================================
  // 통계 API
  // ============================================

  /**
   * 시스템 통계 가져오기
   */
  async getSystemStats() {
    try {
      const response = await axiosClient.get('/api/admin/stats');
      return response.data;
    } catch (error) {
      this.handle403(error);
    }
  }
}

// 싱글톤 인스턴스 생성 및 내보내기
const adminAPI = new AdminAPI();
export default adminAPI;