import { defineConfig, loadEnv } from 'vite'
import react from '@vitejs/plugin-react'

// https://vitejs.dev/config/
export default defineConfig(({ mode }) => {
  // Load env file based on `mode` in the current working directory.
  const env = loadEnv(mode, process.cwd(), '')

  // Use VITE_API_URL from .env or fallback to default
  const apiUrl = env.VITE_API_URL || 'http://localhost:8080'
  const frontendPort = parseInt(env.VITE_PORT) || 5173

  return {
    plugins: [react()],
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