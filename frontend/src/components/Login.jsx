// 로그인 컴포넌트
import { useState } from 'react';
import { useNavigate, Link } from 'react-router-dom';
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
      setError(result.message || '로그인 실패. 사용자명과 비밀번호를 확인해주세요.');
      setIsLoading(false);
    }
  };

  return (
    <div className="container">
      <div className="login-box">
        <h1>OTT 스트리밍</h1>
        <p className="subtitle">환영합니다</p>

        <form onSubmit={handleSubmit}>
          <div className="input-group">
            <label htmlFor="username">사용자명</label>
            <input
              type="text"
              id="username"
              name="username"
              value={formData.username}
              onChange={handleChange}
              required
              placeholder="사용자명을 입력하세요"
              disabled={isLoading}
            />
          </div>

          <div className="input-group">
            <label htmlFor="password">비밀번호</label>
            <input
              type="password"
              id="password"
              name="password"
              value={formData.password}
              onChange={handleChange}
              required
              placeholder="비밀번호를 입력하세요"
              disabled={isLoading}
            />
          </div>

          <button
            type="submit"
            className="btn-primary"
            disabled={isLoading}
          >
            {isLoading ? '로그인 중...' : '로그인'}
          </button>

          {error && (
            <div className="error-message show">
              {error}
            </div>
          )}
        </form>

        <div className="test-accounts">
          <p>테스트 계정:</p>
          <ul>
            <li>admin / admin123</li>
            <li>user1 / pass123</li>
            <li>user2 / pass123</li>
          </ul>
        </div>

        <div className="register-link" style={{ marginTop: '20px', textAlign: 'center' }}>
          <p style={{ color: '#666', marginBottom: '10px' }}>
            계정이 없으신가요?
          </p>
          <Link
            to="/register"
            style={{
              color: '#4a9eff',
              textDecoration: 'none',
              fontWeight: 'bold',
              fontSize: '16px'
            }}
          >
            회원가입
          </Link>
        </div>
      </div>
    </div>
  );
};

export default Login;
