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
      className="fixed inset-0 bg-black/90 backdrop-blur-sm flex items-center justify-center z-50"
      onClick={(e) => {
        if (e.target === e.currentTarget && onClose) {
          onClose();
        }
      }}
    >
      <div className="bg-zinc-900 border-2 border-zinc-800 p-8 max-w-md w-full mx-4">
        <h2 className="text-3xl font-black text-white mb-2 uppercase tracking-tighter">
          시청 기록 발견
        </h2>
        <div className="h-1 w-16 bg-[#ccff00] mb-6"></div>

        <div className="mb-8">
          <p className="text-zinc-300 mb-4">
            이전에 보던 위치부터 계속 시청하시겠습니까?
          </p>

          <div className="bg-zinc-800 border-2 border-zinc-700 p-4">
            <div className="flex justify-between text-xs font-mono text-zinc-500 mb-3 uppercase tracking-wider">
              <span>저장된 위치</span>
              <span className="text-white font-bold">{formatTime(position)} / {formatTime(duration)}</span>
            </div>

            {/* 진행률 바 */}
            <div className="w-full bg-zinc-700 h-2 overflow-hidden">
              <div
                className="bg-[#ccff00] h-full transition-all duration-300"
                style={{ width: `${progress}%` }}
              />
            </div>

            <div className="text-center text-xs font-bold text-zinc-400 mt-3 uppercase tracking-wider">
              {progress.toFixed(1)}% 시청 완료
            </div>
          </div>
        </div>

        <div className="flex gap-3">
          <button
            onClick={onStartOver}
            className="flex-1 border-2 border-zinc-700 text-zinc-400 hover:text-white hover:border-zinc-500 font-bold py-4 px-4 transition-all uppercase tracking-wider text-sm"
          >
            처음부터 보기
          </button>

          <button
            onClick={onContinue}
            className="flex-1 bg-[#ccff00] text-black hover:shadow-[0_0_20px_rgba(204,255,0,0.3)] font-bold py-4 px-4 transition-all uppercase tracking-wider text-sm"
          >
            이어보기
          </button>
        </div>

        {onClose && (
          <button
            onClick={onClose}
            className="w-full mt-4 text-zinc-500 hover:text-zinc-300 text-xs py-2 transition-colors uppercase tracking-wider font-bold"
          >
            뒤로가기
          </button>
        )}
      </div>
    </div>
  );
};

export default ContinueWatchingModal;
