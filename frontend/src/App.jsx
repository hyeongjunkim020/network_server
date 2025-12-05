// 메인 애플리케이션 컴포넌트
import { useEffect } from 'react';
import { BrowserRouter as Router, Routes, Route, Navigate } from 'react-router-dom';
import { isAuthenticated } from './services/auth';
import { warmupAltSvc, warmupQuicConnection } from './services/quicWarmup';
import Login from './components/Login';
import Register from './components/Register';
import VideoList from './components/VideoList';
import VideoPlayer from './components/VideoPlayer';
import FileManager from './components/FileManager';
import Upload from './components/Upload';

// Error Boundary 컴포넌트
import AppErrorBoundary from './components/AppErrorBoundary';
import PageErrorBoundary from './components/PageErrorBoundary';

// 관리자 컴포넌트
import AdminRoute from './components/admin/AdminRoute';
import AdminDashboard from './components/admin/AdminDashboard';
import AdminUsers from './components/admin/AdminUsers';
import AdminVideos from './components/admin/AdminVideos';

// 보호된 라우트 컴포넌트
const ProtectedRoute = ({ children }) => {
  if (!isAuthenticated()) {
    return <Navigate to="/" replace />;
  }
  return children;
};

// 로그인 리다이렉트 (이미 로그인된 경우)
const LoginRedirect = ({ children }) => {
  if (isAuthenticated()) {
    return <Navigate to="/videos" replace />;
  }
  return children;
};

function App() {
  // QUIC 워밍업: 앱 마운트 시 한 번 실행
  useEffect(() => {
    const initQuicWarmup = async () => {
      // 1단계: HTTP/1.1 API로 Alt-Svc 헤더 캐싱
      await warmupAltSvc();

      // 2단계: QUIC /health 핑으로 연결 확립
      await warmupQuicConnection();
    };

    initQuicWarmup();
  }, []);

  return (
    <AppErrorBoundary>
      <Router>
        <Routes>
          {/* 로그인 페이지 */}
          <Route
            path="/"
            element={
              <PageErrorBoundary>
                <LoginRedirect>
                  <Login />
                </LoginRedirect>
              </PageErrorBoundary>
            }
          />

          {/* 회원가입 페이지 */}
          <Route
            path="/register"
            element={
              <PageErrorBoundary>
                <LoginRedirect>
                  <Register />
                </LoginRedirect>
              </PageErrorBoundary>
            }
          />

          {/* 비디오 목록 페이지 */}
          <Route
            path="/videos"
            element={
              <PageErrorBoundary>
                <ProtectedRoute>
                  <VideoList />
                </ProtectedRoute>
              </PageErrorBoundary>
            }
          />

          {/* 비디오 플레이어 페이지 */}
          <Route
            path="/player/:id"
            element={
              <PageErrorBoundary>
                <ProtectedRoute>
                  <VideoPlayer />
                </ProtectedRoute>
              </PageErrorBoundary>
            }
          />

          {/* 파일 관리자 페이지 */}
          <Route
            path="/files"
            element={
              <PageErrorBoundary>
                <ProtectedRoute>
                  <FileManager />
                </ProtectedRoute>
              </PageErrorBoundary>
            }
          />

          {/* 업로드 페이지 */}
          <Route
            path="/upload"
            element={
              <PageErrorBoundary>
                <ProtectedRoute>
                  <Upload />
                </ProtectedRoute>
              </PageErrorBoundary>
            }
          />

          {/* 관리자 대시보드 */}
          <Route
            path="/admin"
            element={
              <PageErrorBoundary>
                <AdminRoute>
                  <AdminDashboard />
                </AdminRoute>
              </PageErrorBoundary>
            }
          />

          {/* 관리자 - 사용자 관리 */}
          <Route
            path="/admin/users"
            element={
              <PageErrorBoundary>
                <AdminRoute>
                  <AdminUsers />
                </AdminRoute>
              </PageErrorBoundary>
            }
          />

          {/* 관리자 - 영상 관리 */}
          <Route
            path="/admin/videos"
            element={
              <PageErrorBoundary>
                <AdminRoute>
                  <AdminVideos />
                </AdminRoute>
              </PageErrorBoundary>
            }
          />

          {/* 404 페이지 - 비디오 목록으로 리다이렉트 */}
          <Route path="*" element={<Navigate to="/videos" replace />} />
        </Routes>
      </Router>
    </AppErrorBoundary>
  );
}

export default App;
