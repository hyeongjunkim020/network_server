import { useState } from 'react';
import { XMarkIcon } from '@heroicons/react/24/outline';

/**
 * 사용자 추가/편집 모달
 */
const UserModal = ({ user, onClose, onSave }) => {
  const [formData, setFormData] = useState({
    username: user?.username || '',
    password: '',
    is_admin: user?.is_admin || false
  });

  const [errors, setErrors] = useState({});

  const handleChange = (e) => {
    const { name, value, type, checked } = e.target;
    setFormData(prev => ({
      ...prev,
      [name]: type === 'checkbox' ? checked : value
    }));
    // 에러 제거
    if (errors[name]) {
      setErrors(prev => ({ ...prev, [name]: '' }));
    }
  };

  const validateForm = () => {
    const newErrors = {};

    if (!formData.username.trim()) {
      newErrors.username = '사용자명은 필수입니다.';
    } else if (formData.username.length < 3) {
      newErrors.username = '사용자명은 최소 3자 이상이어야 합니다.';
    }

    if (!user && !formData.password) {
      newErrors.password = '비밀번호는 필수입니다.';
    } else if (formData.password && formData.password.length < 6) {
      newErrors.password = '비밀번호는 최소 6자 이상이어야 합니다.';
    }

    setErrors(newErrors);
    return Object.keys(newErrors).length === 0;
  };

  const handleSubmit = (e) => {
    e.preventDefault();
    if (validateForm()) {
      onSave(formData);
    }
  };

  return (
    <div className="fixed inset-0 z-50 flex items-center justify-center p-4 bg-black/80 backdrop-blur-sm">
      <div className="bg-zinc-900 border-2 border-zinc-800 w-full max-w-md">
        {/* 헤더 */}
        <div className="flex items-center justify-between p-6 border-b-2 border-zinc-800">
          <h2 className="text-2xl font-black text-white uppercase tracking-wider">
            {user ? '사용자 편집' : '새 사용자 추가'}
          </h2>
          <button
            onClick={onClose}
            className="p-2 border border-zinc-700 text-zinc-400 hover:text-white hover:border-zinc-500 transition-all"
          >
            <XMarkIcon className="w-5 h-5" />
          </button>
        </div>

        {/* 폼 */}
        <form onSubmit={handleSubmit}>
          <div className="p-6 space-y-6">
            {/* 사용자명 */}
            <div>
              <label className="block text-xs font-bold text-zinc-500 uppercase tracking-wider mb-3">
                사용자명 <span className="text-[#ccff00]">*</span>
              </label>
              <input
                type="text"
                name="username"
                value={formData.username}
                onChange={handleChange}
                disabled={!!user}
                className="w-full px-4 py-3 bg-zinc-800 border-2 border-zinc-700 text-white focus:border-[#ccff00] focus:outline-none disabled:opacity-50 disabled:cursor-not-allowed uppercase tracking-wide"
                placeholder="사용자명 입력"
              />
              {errors.username && (
                <p className="mt-2 text-sm text-red-400">{errors.username}</p>
              )}
            </div>

            {/* 비밀번호 */}
            <div>
              <label className="block text-xs font-bold text-zinc-500 uppercase tracking-wider mb-3">
                비밀번호 {!user && <span className="text-[#ccff00]">*</span>}
              </label>
              <input
                type="password"
                name="password"
                value={formData.password}
                onChange={handleChange}
                className="w-full px-4 py-3 bg-zinc-800 border-2 border-zinc-700 text-white focus:border-[#ccff00] focus:outline-none"
                placeholder={user ? '변경할 경우만 입력' : '비밀번호 입력'}
              />
              {errors.password && (
                <p className="mt-2 text-sm text-red-400">{errors.password}</p>
              )}
            </div>

            {/* 관리자 권한 */}
            <div className="pt-2">
              <label className="flex items-center cursor-pointer group">
                <input
                  type="checkbox"
                  name="is_admin"
                  checked={formData.is_admin}
                  onChange={handleChange}
                  className="w-5 h-5 bg-zinc-800 border-2 border-zinc-700 checked:bg-[#ccff00] checked:border-[#ccff00] focus:ring-0 focus:ring-offset-0 cursor-pointer"
                />
                <span className="ml-3 text-sm font-bold text-zinc-400 group-hover:text-white uppercase tracking-wider">
                  관리자 권한 부여
                </span>
              </label>
            </div>
          </div>

          {/* 버튼 */}
          <div className="flex items-center justify-end p-6 border-t-2 border-zinc-800 space-x-3">
            <button
              type="button"
              onClick={onClose}
              className="px-6 py-3 border-2 border-zinc-700 text-zinc-400 hover:text-white hover:border-zinc-500 transition-all text-xs uppercase tracking-wider font-bold"
            >
              취소
            </button>
            <button
              type="submit"
              className="px-6 py-3 bg-[#ccff00] text-black hover:shadow-[0_0_20px_rgba(204,255,0,0.3)] transition-all text-xs uppercase tracking-wider font-bold"
            >
              {user ? '수정' : '추가'}
            </button>
          </div>
        </form>
      </div>
    </div>
  );
};

export default UserModal;