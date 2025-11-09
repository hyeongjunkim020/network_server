// 로그인 컴포넌트
import { useState } from 'react';
import { useNavigate } from 'react-router-dom';
import { login } from '../services/auth';

const Login = () => {
  const navigate = useNavigate();
  const [formData, setFormData] = useState({
    username: '',
    password: '',
  });
  const [error, setError] = useState('');
  const [isLoading, setIsLoading] = useState(false);

  // 입력값 변경 핸들러
  const handleChange = (e) => {
    setFormData({
      ...formData,
      [e.target.name]: e.target.value,
    });
  };

  // 로그인 폼 제출
  const handleSubmit = async (e) => {
    e.preventDefault();
    setError('');
    setIsLoading(true);

    const result = await login(formData.username, formData.password);

    if (result.success) {
      // 로그인 성공 시 비디오 목록 페이지로 이동
      navigate('/videos');
    } else {
      // 로그인 실패 시 에러 메시지 표시
      setError(result.message || 'Login failed. Please check your credentials.');
      setIsLoading(false);
    }
  };

  return (
    <div className="container">
      <div className="login-box">
        <h1>OTT Streaming</h1>
        <p className="subtitle">Welcome Back</p>

        <form onSubmit={handleSubmit}>
          <div className="input-group">
            <label htmlFor="username">Username</label>
            <input
              type="text"
              id="username"
              name="username"
              value={formData.username}
              onChange={handleChange}
              required
              placeholder="Enter your username"
              disabled={isLoading}
            />
          </div>

          <div className="input-group">
            <label htmlFor="password">Password</label>
            <input
              type="password"
              id="password"
              name="password"
              value={formData.password}
              onChange={handleChange}
              required
              placeholder="Enter your password"
              disabled={isLoading}
            />
          </div>

          <button
            type="submit"
            className="btn-primary"
            disabled={isLoading}
          >
            {isLoading ? 'Logging in...' : 'Login'}
          </button>

          {error && (
            <div className="error-message show">
              {error}
            </div>
          )}
        </form>

        <div className="test-accounts">
          <p>Test Accounts:</p>
          <ul>
            <li>admin / admin123</li>
            <li>user1 / pass123</li>
            <li>user2 / pass123</li>
          </ul>
        </div>
      </div>
    </div>
  );
};

export default Login;
