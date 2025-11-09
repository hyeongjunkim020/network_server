// 인증 서비스 - JWT Token Authentication
import axios from 'axios';
import CONFIG from '../config';

// Configure axios defaults
axios.defaults.headers.common['Content-Type'] = 'application/json';

// Add JWT token to all requests if available
axios.interceptors.request.use(
  config => {
    const token = localStorage.getItem('jwtToken');
    if (token) {
      config.headers.Authorization = `Bearer ${token}`;
    }
    return config;
  },
  error => {
    return Promise.reject(error);
  }
);

// Handle 401 responses globally
axios.interceptors.response.use(
  response => response,
  error => {
    if (error.response?.status === 401) {
      // Token expired or invalid
      logout();
    }
    return Promise.reject(error);
  }
);

// 로그인
export const login = async (username, password) => {
  try {
    const response = await axios.post(`${CONFIG.API_ENDPOINT}/login`, {
      username,
      password,
    });

    const data = response.data;

    if (data.success) {
      // Store JWT token and user info
      localStorage.setItem('jwtToken', data.token);
      localStorage.setItem('userId', data.userId);
      localStorage.setItem('username', username);
      localStorage.setItem('sessionId', data.sessionId);
      localStorage.setItem('isAdmin', data.isAdmin ? 'true' : 'false');

      // Decode JWT to get expiration
      try {
        const tokenParts = data.token.split('.');
        const payload = JSON.parse(atob(tokenParts[1]));
        localStorage.setItem('tokenExpiry', payload.exp);
      } catch (e) {
        console.error('Error decoding token:', e);
      }

      return { success: true, user: data };
    }

    return { success: false, message: data.message };
  } catch (error) {
    console.error('Login error:', error);
    return {
      success: false,
      message: error.response?.data?.message || 'Unable to connect to server'
    };
  }
};

// 로그아웃
export const logout = () => {
  localStorage.clear();
  window.location.href = '/';
};

// 인증 상태 확인 - Check JWT token validity
export const isAuthenticated = () => {
  const token = localStorage.getItem('jwtToken');
  if (!token) return false;

  // Check token expiration
  const expiry = localStorage.getItem('tokenExpiry');
  if (expiry) {
    const now = Math.floor(Date.now() / 1000);
    if (now >= parseInt(expiry)) {
      // Token expired
      logout();
      return false;
    }
  }

  return true;
};

// Refresh token if needed (called before API requests)
export const refreshTokenIfNeeded = async () => {
  const expiry = localStorage.getItem('tokenExpiry');
  if (!expiry) return false;

  const now = Math.floor(Date.now() / 1000);
  const timeUntilExpiry = parseInt(expiry) - now;

  // Refresh if less than 5 minutes until expiry
  if (timeUntilExpiry < 300) {
    try {
      const response = await axios.post(`${CONFIG.API_ENDPOINT}/refresh-token`, {
        sessionId: localStorage.getItem('sessionId')
      });

      if (response.data.success) {
        localStorage.setItem('jwtToken', response.data.token);

        // Update expiry
        const tokenParts = response.data.token.split('.');
        const payload = JSON.parse(atob(tokenParts[1]));
        localStorage.setItem('tokenExpiry', payload.exp);

        return true;
      }
    } catch (error) {
      console.error('Token refresh failed:', error);
      logout();
      return false;
    }
  }

  return true;
};

// 관리자 권한 확인
export const isAdmin = () => {
  return localStorage.getItem('isAdmin') === 'true';
};

// 현재 사용자 정보 가져오기
export const getCurrentUser = () => {
  return {
    userId: localStorage.getItem('userId'),
    username: localStorage.getItem('username'),
    sessionId: localStorage.getItem('sessionId'),
    isAdmin: isAdmin(),
  };
};
