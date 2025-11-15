import { useEffect } from 'react';

/**
 * 이어보기 모달 컴포넌트
 * 이전 시청 기록이 있을 때 표시되며, 사용자가 이어보기 또는 처음부터 보기를 선택할 수 있음
 */
const ContinueWatchingModal = ({ position, duration, onContinue, onStartOver, onClose }) => {
  const formatTime = (seconds) => {
    const hrs = Math.floor(seconds / 3600);
    const mins = Math.floor((seconds % 3600) / 60);
    const secs = Math.floor(seconds % 60);

    if (hrs > 0) {
      return `${hrs}:${String(mins).padStart(2, '0')}:${String(secs).padStart(2, '0')}`;
    }
    return `${mins}:${String(secs).padStart(2, '0')}`;
  };

  const progress = duration > 0 ? (position / duration) * 100 : 0;

  useEffect(() => {
    const handleEscape = (e) => {
      if (e.key === 'Escape' && onClose) {
        onClose();
      }
    };

    document.addEventListener('keydown', handleEscape);
    return () => document.removeEventListener('keydown', handleEscape);
  }, [onClose]);

  return (
    <div
      className="fixed inset-0 bg-black bg-opacity-75 flex items-center justify-center z-50"
      onClick={(e) => {
        if (e.target === e.currentTarget && onClose) {
          onClose();
        }
      }}
    >
      <div className="bg-gray-900 rounded-lg p-8 max-w-md w-full mx-4 shadow-2xl border border-gray-700">
        <h2 className="text-2xl font-bold text-white mb-4">
          시청 기록 발견
        </h2>

        <div className="mb-6">
          <p className="text-gray-300 mb-3">
            이전에 보던 위치부터 계속 시청하시겠습니까?
          </p>

          <div className="bg-gray-800 rounded-lg p-4">
            <div className="flex justify-between text-sm text-gray-400 mb-2">
              <span>저장된 위치</span>
              <span>{formatTime(position)} / {formatTime(duration)}</span>
            </div>

            {/* 진행률 바 */}
            <div className="w-full bg-gray-700 rounded-full h-2 overflow-hidden">
              <div
                className="bg-red-600 h-full rounded-full transition-all duration-300"
                style={{ width: `${progress}%` }}
              />
            </div>

            <div className="text-center text-sm text-gray-400 mt-2">
              {progress.toFixed(1)}% 시청 완료
            </div>
          </div>
        </div>

        <div className="flex gap-3">
          <button
            onClick={onStartOver}
            className="flex-1 bg-gray-700 hover:bg-gray-600 text-white font-medium py-3 px-4 rounded-lg transition-colors duration-200"
          >
            처음부터 보기
          </button>

          <button
            onClick={onContinue}
            className="flex-1 bg-red-600 hover:bg-red-700 text-white font-medium py-3 px-4 rounded-lg transition-colors duration-200"
          >
            이어보기
          </button>
        </div>

        {onClose && (
          <button
            onClick={onClose}
            className="w-full mt-3 text-gray-400 hover:text-white text-sm py-2 transition-colors duration-200"
          >
            취소
          </button>
        )}
      </div>
    </div>
  );
};

export default ContinueWatchingModal;
