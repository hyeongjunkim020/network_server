// Central configuration file for frontend
// All environment variables and configuration should be accessed through this file

export const CONFIG = {
  // API Configuration
  API_BASE_URL: import.meta.env.VITE_API_URL || 'http://localhost:8080',
  API_PATH: '/api',
  API_TIMEOUT: parseInt(import.meta.env.VITE_API_TIMEOUT) || 30000,

  // Full API endpoint
  get API_ENDPOINT() {
    return `${this.API_BASE_URL}${this.API_PATH}`;
  },

  // WebSocket Configuration (if needed in future)
  get WS_ENDPOINT() {
    const wsProtocol = this.API_BASE_URL.startsWith('https') ? 'wss' : 'ws';
    const wsHost = this.API_BASE_URL.replace(/^https?:\/\//, '');
    return `${wsProtocol}://${wsHost}/ws`;
  },

  // Upload Configuration
  MAX_UPLOAD_SIZE: parseInt(import.meta.env.VITE_MAX_UPLOAD_SIZE) || 5368709120, // 5GB default
  ALLOWED_VIDEO_FORMATS: (import.meta.env.VITE_ALLOWED_FORMATS || 'mp4,mkv,avi,mov,webm').split(','),

  // UI Configuration
  ITEMS_PER_PAGE: parseInt(import.meta.env.VITE_ITEMS_PER_PAGE) || 20,
  WATCH_HISTORY_SAVE_INTERVAL: parseInt(import.meta.env.VITE_SAVE_INTERVAL) || 10000, // 10 seconds

  // Feature Flags
  ENABLE_RECOMMENDATIONS: import.meta.env.VITE_ENABLE_RECOMMENDATIONS === 'true',
  ENABLE_ADMIN_FEATURES: import.meta.env.VITE_ENABLE_ADMIN === 'true',
};

// Validate required configuration
const validateConfig = () => {
  const required = ['API_BASE_URL'];
  const missing = required.filter(key => !CONFIG[key]);

  if (missing.length > 0) {
    console.error('Missing required configuration:', missing.join(', '));
    console.error('Please check your .env file');
  }

  // Log configuration in development
  if (import.meta.env.DEV) {
    console.log('Frontend Configuration:', {
      API_ENDPOINT: CONFIG.API_ENDPOINT,
      API_TIMEOUT: CONFIG.API_TIMEOUT,
      MAX_UPLOAD_SIZE: CONFIG.MAX_UPLOAD_SIZE,
    });
  }
};

validateConfig();

export default CONFIG;