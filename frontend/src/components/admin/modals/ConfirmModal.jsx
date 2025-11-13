import React, { useState } from 'react';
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
    <div className="fixed inset-0 z-50 flex items-center justify-center p-4 bg-black bg-opacity-75">
      <div className="bg-gray-800 rounded-lg w-full max-w-md">
        <div className="p-6">
          {/* 아이콘과 제목 */}
          <div className="flex items-center mb-4">
            {danger && (
              <div className="flex-shrink-0 w-10 h-10 rounded-full bg-red-900/20 flex items-center justify-center mr-3">
                <ExclamationTriangleIcon className="w-6 h-6 text-red-500" />
              </div>
            )}
            <h3 className="text-lg font-semibold text-white">{title}</h3>
          </div>

          {/* 메시지 */}
          <p className="text-gray-300 mb-6">{message}</p>

          {/* 비밀번호 필드 (필요한 경우) */}
          {showPasswordField && (
            <div className="mb-4">
              <label className="block text-sm font-medium text-gray-300 mb-2">
                새 비밀번호
              </label>
              <input
                type="password"
                value={password}
                onChange={(e) => {
                  setPassword(e.target.value);
                  setError('');
                }}
                className="w-full px-3 py-2 bg-gray-700 text-white rounded-md border border-gray-600 focus:border-red-600 focus:outline-none"
                placeholder="새 비밀번호 입력"
                autoFocus
              />
              {error && (
                <p className="mt-1 text-sm text-red-400">{error}</p>
              )}
            </div>
          )}

          {/* 버튼들 */}
          <div className="flex items-center justify-end space-x-3">
            <button
              onClick={onCancel}
              className="px-4 py-2 text-gray-300 hover:text-white transition-colors duration-200"
            >
              {cancelText}
            </button>
            <button
              onClick={handleConfirm}
              className={`px-4 py-2 rounded-md text-white transition-colors duration-200 ${
                danger
                  ? 'bg-red-600 hover:bg-red-700'
                  : 'bg-blue-600 hover:bg-blue-700'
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