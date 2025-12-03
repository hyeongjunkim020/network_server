import { defineConfig, loadEnv } from 'vite'
import react from '@vitejs/plugin-react'

/**
 * CSP nonce 플레이스홀더 플러그인 (Phase 8.3)
 * 빌드된 HTML의 script/link 태그에 %CSP_NONCE% 플레이스홀더 삽입
 * 백엔드에서 런타임에 실제 nonce 값으로 치환
 */
function cspNoncePlugin() {
  return {
    name: 'csp-nonce-plugin',
    enforce: 'post', // 다른 플러그인 처리 후 실행
    transformIndexHtml(html) {
      // script type="module" 태그에 nonce 플레이스홀더 추가
      html = html.replace(
        /<script\s+type="module"\s+crossorigin/gi,
        '<script nonce="%CSP_NONCE%" type="module" crossorigin'
      );
      // link rel="stylesheet" 태그에 nonce 플레이스홀더 추가
      html = html.replace(
        /<link\s+rel="stylesheet"\s+crossorigin/gi,
        '<link nonce="%CSP_NONCE%" rel="stylesheet" crossorigin'
      );
      return html;
    }
  };
}

// https://vitejs.dev/config/
export default defineConfig(({ mode }) => {
  // Load env file based on `mode` in the current working directory.
  const env = loadEnv(mode, process.cwd(), '')

  // Use VITE_API_URL from .env or fallback to default
  const apiUrl = env.VITE_API_URL || 'http://localhost:8080'
  const frontendPort = parseInt(env.VITE_PORT) || 5173

  return {
    plugins: [react(), cspNoncePlugin()],
    server: {
      port: frontendPort,
      proxy: {
        '/api': {
          target: apiUrl,
          changeOrigin: true
        },
        '/stream': {
          target: apiUrl,
          changeOrigin: true
        },
        '/public': {
          target: apiUrl,
          changeOrigin: true
        }
      }
    }
  }
})