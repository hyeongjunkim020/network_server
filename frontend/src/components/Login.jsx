// HOFLEX 로그인 - Digital Portal
import { useState } from 'react';
import { useNavigate } from 'react-router-dom';
import { login } from '../services/auth';
import { warmupAltSvc, startQuicKeepalive } from '../services/quicWarmup';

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

    // 클라이언트 측 유효성 검사
    if (formData.username.length < 3) {
      setError('사용자명은 최소 3자 이상이어야 합니다.');
      setIsLoading(false);
      return;
    }

    if (formData.password.length < 6) {
      setError('비밀번호는 최소 6자 이상이어야 합니다.');
      setIsLoading(false);
      return;
    }

    const result = await login(formData.username, formData.password);

    if (result.success) {
      // QUIC 워밍업: Alt-Svc 캐싱 + Keepalive 시작
      await warmupAltSvc();
      startQuicKeepalive();

      // 로그인 성공 시 비디오 목록 페이지로 이동
      navigate('/videos');
    } else {
      // 로그인 실패 시 에러 메시지 표시
      setError(result.message || '로그인 실패. 사용자명과 비밀번호를 확인해주세요.');
      setIsLoading(false);
    }
  };

  return (
    <div className="min-h-screen bg-gradient-to-b from-zinc-900 to-black noise-texture flex flex-col">
      {/* Main Content */}
      <div className="flex-1 flex items-center justify-center px-4">
        {/* Desktop: Split Screen Layout */}
        <div className="w-full max-w-6xl grid md:grid-cols-2 gap-0 md:gap-16 items-center">

        {/* Left: HOFLEX Branding - Digital Portal */}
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

        {/* Right: Login Form */}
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

          {/* Login Form */}
          <form onSubmit={handleSubmit} className="space-y-8">
            <div>
              <input
                type="text"
                id="username"
                name="username"
                value={formData.username}
                onChange={handleChange}
                required
                minLength={3}
                placeholder="아이디"
                disabled={isLoading}
                autoComplete="off"
                className="input-neon w-full text-lg focus:placeholder-transparent"
              />
            </div>

            <div>
              <input
                type="password"
                id="password"
                name="password"
                value={formData.password}
                onChange={handleChange}
                required
                minLength={6}
                placeholder="비밀번호"
                disabled={isLoading}
                autoComplete="off"
                className="input-neon w-full text-lg focus:placeholder-transparent"
              />
            </div>

            {error && (
              <div className="bg-red-950/50 border-l-4 border-red-500 px-4 py-3">
                <p className="text-red-300 text-sm">{error}</p>
              </div>
            )}

            <button
              type="submit"
              className={`w-full text-xl uppercase tracking-wider px-8 py-4 font-bold transition-all duration-300 ${
                formData.username && formData.password
                  ? 'bg-[#ccff00] text-black hover:shadow-[0_0_30px_rgba(204,255,0,0.5)] hover:scale-105'
                  : 'bg-zinc-800 text-zinc-500 cursor-not-allowed'
              }`}
              disabled={isLoading || !formData.username || !formData.password}
            >
              {isLoading ? '접속 중...' : '로그인'}
            </button>

          </form>
        </div>
        </div>
      </div>

      {/* Footer */}
      <div className="py-4 text-center">
        <p className="text-zinc-600 text-xs">© 2025 hoflex. All rights reserved.</p>
      </div>
    </div>
  );
};

export default Login;
