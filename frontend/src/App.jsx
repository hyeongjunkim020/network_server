// 메인 애플리케이션 컴포넌트
import { BrowserRouter as Router, Routes, Route, Navigate } from 'react-router-dom';
import { isAuthenticated } from './services/auth';
import Login from './components/Login';
import Register from './components/Register';
import VideoList from './components/VideoList';
import VideoPlayer from './components/VideoPlayer';
import FileManager from './components/FileManager';
import Upload from './components/Upload';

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
  return (
    <Router>
      <Routes>
        {/* 로그인 페이지 */}
        <Route
          path="/"
          element={
            <LoginRedirect>
              <Login />
            </LoginRedirect>
          }
        />

        {/* 회원가입 페이지 */}
        <Route
          path="/register"
          element={
            <LoginRedirect>
              <Register />
            </LoginRedirect>
          }
        />

        {/* 비디오 목록 페이지 */}
        <Route
          path="/videos"
          element={
            <ProtectedRoute>
              <VideoList />
            </ProtectedRoute>
          }
        />

        {/* 비디오 플레이어 페이지 */}
        <Route
          path="/player/:id"
          element={
            <ProtectedRoute>
              <VideoPlayer />
            </ProtectedRoute>
          }
        />

        {/* 파일 관리자 페이지 */}
        <Route
          path="/files"
          element={
            <ProtectedRoute>
              <FileManager />
            </ProtectedRoute>
          }
        />

        {/* 업로드 페이지 */}
        <Route
          path="/upload"
          element={
            <ProtectedRoute>
              <Upload />
            </ProtectedRoute>
          }
        />

        {/* 404 페이지 - 비디오 목록으로 리다이렉트 */}
        <Route path="*" element={<Navigate to="/videos" replace />} />
      </Routes>
    </Router>
  );
}

export default App;
