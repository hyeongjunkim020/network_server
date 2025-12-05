// HOFLEX 회원가입 - Digital Portal
import { useState } from 'react';
import { useNavigate, Link } from 'react-router-dom';
import axios from 'axios';
import CONFIG from '../config';
import { login } from '../services/auth';

const Register = () => {
  const [username, setUsername] = useState('');
  const [password, setPassword] = useState('');
  const [confirmPassword, setConfirmPassword] = useState('');
  const [error, setError] = useState('');
  const [loading, setLoading] = useState(false);
  const navigate = useNavigate();

  const handleSubmit = async (e) => {
    e.preventDefault();
    setError('');

    // 유효성 검사
    if (!username || !password) {
      setError('사용자명과 비밀번호를 입력해주세요.');
      return;
    }

    if (username.length < 3) {
      setError('사용자명은 최소 3자 이상이어야 합니다.');
      return;
    }

    if (password !== confirmPassword) {
      setError('비밀번호가 일치하지 않습니다.');
      return;
    }

    if (password.length < 6) {
      setError('비밀번호는 최소 6자 이상이어야 합니다.');
      return;
    }

    setLoading(true);

    try {
      // 회원가입 요청
      const registerResponse = await axios.post(`${CONFIG.API_ENDPOINT}/api/register`, {
        username,
        password
      });

      if (registerResponse.data.success) {
        // 회원가입 성공 후 자동 로그인
        const loginResult = await login(username, password);

        if (loginResult.success) {
          navigate('/videos');
        } else {
          // 로그인 실패 시 로그인 페이지로
          navigate('/');
        }
      } else {
        setError(registerResponse.data.message || '회원가입에 실패했습니다.');
      }
    } catch (err) {
      if (err.response?.data?.message) {
        setError(err.response.data.message);
      } else {
        setError('서버 연결에 실패했습니다. 나중에 다시 시도해주세요.');
      }
    } finally {
      setLoading(false);
    }
  };

  return (
    <div className="min-h-screen bg-gradient-to-b from-zinc-900 to-black noise-texture flex items-center justify-center px-4">
      {/* Desktop: Split Screen Layout */}
      <div className="w-full max-w-6xl grid md:grid-cols-2 gap-0 md:gap-16 items-center">

        {/* Left: HOFLEX Branding */}
        <div className="hidden md:block">
          <div className="space-y-8">
            <h1 className="font-daegu text-[#ccff00] text-9xl font-black tracking-tighter leading-none">
              HOFLEX
            </h1>
            <div className="space-y-3">
              <p className="font-daegu text-white text-4xl font-black tracking-tighter">
                취향을 플렉스하다
              </p>
              <p className="text-zinc-500 text-xs uppercase tracking-[0.3em] font-light">
                FLEX YOUR TASTE
              </p>
            </div>
            <div className="h-1 w-40 bg-[#ccff00] shadow-[0_0_20px_rgba(204,255,0,0.5)]"></div>
            <p className="text-zinc-600 text-xs uppercase tracking-widest">
              김형준, 서송재<br/>
              호서대학교 컴퓨터공학부
            </p>
          </div>
        </div>

        {/* Right: Register Form */}
        <div className="w-full max-w-md mx-auto">
          {/* Mobile Logo */}
          <div className="md:hidden text-center mb-12">
            <h1 className="font-daegu text-[#ccff00] text-7xl font-black tracking-tighter">
              HOFLEX
            </h1>
            <div className="h-1 w-24 bg-[#ccff00] mx-auto my-4"></div>
            <p className="font-daegu text-white text-2xl font-black tracking-tighter">
              취향을 플렉스하다
            </p>
            <p className="text-zinc-600 text-xs mt-2 uppercase tracking-[0.3em] font-light">
              FLEX YOUR TASTE
            </p>
          </div>

          {/* Register Form */}
          <form onSubmit={handleSubmit} className="space-y-8">
            <div>
              <label className="block text-zinc-400 text-xs uppercase tracking-wider mb-3">
                사용자명
              </label>
              <input
                type="text"
                value={username}
                onChange={(e) => setUsername(e.target.value)}
                placeholder="사용자명을 입력하세요"
                disabled={loading}
                minLength={3}
                required
                className="input-neon w-full text-lg"
              />
              <p className="mt-2 text-xs text-zinc-600">최소 3자 이상</p>
            </div>

            <div>
              <label className="block text-zinc-400 text-xs uppercase tracking-wider mb-3">
                비밀번호
              </label>
              <input
                type="password"
                value={password}
                onChange={(e) => setPassword(e.target.value)}
                placeholder="••••••••"
                disabled={loading}
                minLength={6}
                required
                className="input-neon w-full text-lg"
              />
              <p className="mt-2 text-xs text-zinc-600">최소 6자 이상</p>
            </div>

            <div>
              <label className="block text-zinc-400 text-xs uppercase tracking-wider mb-3">
                비밀번호 확인
              </label>
              <input
                type="password"
                value={confirmPassword}
                onChange={(e) => setConfirmPassword(e.target.value)}
                placeholder="••••••••"
                disabled={loading}
                minLength={6}
                required
                className="input-neon w-full text-lg"
              />
            </div>

            {error && (
              <div className="bg-red-950/50 border-l-4 border-red-500 px-4 py-3">
                <p className="text-red-300 text-sm">{error}</p>
              </div>
            )}

            <button
              type="submit"
              disabled={loading}
              className="btn-neon w-full text-xl uppercase tracking-wider"
            >
              {loading ? '처리 중...' : '계정 생성'}
            </button>

            <div className="text-center pt-4 border-t border-zinc-800">
              <p className="text-zinc-500 text-sm">
                이미 계정이 있으신가요?{' '}
                <Link
                  to="/"
                  className="text-[#ccff00] hover:underline font-medium transition-all"
                >
                  로그인
                </Link>
              </p>
            </div>
          </form>
        </div>
      </div>
    </div>
  );
};

export default Register;