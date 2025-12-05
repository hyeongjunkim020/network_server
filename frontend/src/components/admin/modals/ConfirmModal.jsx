import { useState } from 'react';
import { ExclamationTriangleIcon } from '@heroicons/react/24/outline';

/**
 * 확인 모달 컴포넌트
 * 위험한 작업 전 확인을 위한 모달
 */
const ConfirmModal = ({
  title,
  message,
  confirmText = '확인',
  cancelText = '취소',
  danger = false,
  showPasswordField = false,
  onConfirm,
  onCancel
}) => {
  const [password, setPassword] = useState('');
  const [error, setError] = useState('');

  const handleConfirm = () => {
    if (showPasswordField) {
      if (!password.trim()) {
        setError('비밀번호를 입력해주세요.');
        return;
      }
      if (password.length < 6) {
        setError('비밀번호는 최소 6자 이상이어야 합니다.');
        return;
      }
      onConfirm({ password });
    } else {
      onConfirm();
    }
  };

  return (
    <div className="fixed inset-0 z-50 flex items-center justify-center p-4 bg-black/80 backdrop-blur-sm">
      <div className="bg-zinc-900 border-2 border-zinc-800 w-full max-w-md">
        <div className="p-6">
          {/* 아이콘과 제목 */}
          <div className="flex items-center mb-6">
            {danger && (
              <div className="flex-shrink-0 w-12 h-12 bg-red-950/50 border-2 border-red-600 flex items-center justify-center mr-4">
                <ExclamationTriangleIcon className="w-6 h-6 text-red-500" />
              </div>
            )}
            <h3 className="text-xl font-black text-white uppercase tracking-wider">{title}</h3>
          </div>

          {/* 메시지 */}
          <p className="text-zinc-300 mb-6 whitespace-pre-line">{message}</p>

          {/* 비밀번호 필드 (필요한 경우) */}
          {showPasswordField && (
            <div className="mb-6">
              <label className="block text-xs font-bold text-zinc-500 uppercase tracking-wider mb-3">
                새 비밀번호
              </label>
              <input
                type="password"
                value={password}
                onChange={(e) => {
                  setPassword(e.target.value);
                  setError('');
                }}
                className="w-full px-4 py-3 bg-zinc-800 border-2 border-zinc-700 text-white focus:border-[#ccff00] focus:outline-none"
                placeholder="새 비밀번호 입력"
                autoFocus
              />
              {error && (
                <p className="mt-2 text-sm text-red-400">{error}</p>
              )}
            </div>
          )}

          {/* 버튼들 */}
          <div className="flex items-center justify-end space-x-3 pt-4 border-t-2 border-zinc-800">
            <button
              onClick={onCancel}
              className="px-6 py-3 border-2 border-zinc-700 text-zinc-400 hover:text-white hover:border-zinc-500 transition-all text-xs uppercase tracking-wider font-bold"
            >
              {cancelText}
            </button>
            <button
              onClick={handleConfirm}
              className={`px-6 py-3 transition-all text-xs uppercase tracking-wider font-bold ${
                danger
                  ? 'bg-red-600 text-white border-2 border-red-600 hover:bg-red-700 hover:border-red-700'
                  : 'bg-[#ccff00] text-black border-2 border-[#ccff00] hover:shadow-[0_0_20px_rgba(204,255,0,0.3)]'
              }`}
            >
              {confirmText}
            </button>
          </div>
        </div>
      </div>
    </div>
  );
};

export default ConfirmModal;