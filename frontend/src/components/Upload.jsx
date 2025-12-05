// 업로드 컴포넌트
import { useState, useRef } from 'react';
import { useNavigate } from 'react-router-dom';
import { uploadAPI } from '../services/api';
import { logout } from '../services/auth';

const Upload = () => {
  const navigate = useNavigate();
  const fileInputRef = useRef(null);

  const [files, setFiles] = useState([]);
  const [uploadProgress, setUploadProgress] = useState({});
  const [isDragging, setIsDragging] = useState(false);
  const [isUploading, setIsUploading] = useState(false);

  // 드래그 앤 드롭 핸들러
  const handleDragOver = (e) => {
    e.preventDefault();
    setIsDragging(true);
  };

  const handleDragLeave = (e) => {
    e.preventDefault();
    setIsDragging(false);
  };

  const handleDrop = (e) => {
    e.preventDefault();
    setIsDragging(false);

    const droppedFiles = Array.from(e.dataTransfer.files).filter((file) =>
      file.type.startsWith('video/')
    );

    addFiles(droppedFiles);
  };

  // 파일 선택 핸들러
  const handleFileSelect = (e) => {
    const selectedFiles = Array.from(e.target.files);
    addFiles(selectedFiles);
  };

  // 파일 추가
  const addFiles = (newFiles) => {
    const fileObjects = newFiles.map((file) => ({
      file,
      id: Math.random().toString(36).substr(2, 9),
      name: file.name,
      size: file.size,
      status: 'pending',
      progress: 0,
    }));

    setFiles((prev) => [...prev, ...fileObjects]);
  };

  // 파일 제거
  const removeFile = (id) => {
    setFiles((prev) => prev.filter((f) => f.id !== id));
    setUploadProgress((prev) => {
      const newProgress = { ...prev };
      delete newProgress[id];
      return newProgress;
    });
  };

  // 모든 파일 제거
  const clearFiles = () => {
    setFiles([]);
    setUploadProgress({});
    if (fileInputRef.current) {
      fileInputRef.current.value = '';
    }
  };

  // 파일 업로드
  const uploadFiles = async () => {
    if (files.length === 0) {
      alert('업로드할 파일을 선택해주세요.');
      return;
    }

    setIsUploading(true);

    for (const fileObj of files) {
      if (fileObj.status === 'completed') continue;

      try {
        // 진행 상태 업데이트
        setFiles((prev) =>
          prev.map((f) =>
            f.id === fileObj.id ? { ...f, status: 'uploading' } : f
          )
        );

        // 파일 업로드
        await uploadAPI.uploadFile(fileObj.file, (progress) => {
          setUploadProgress((prev) => ({
            ...prev,
            [fileObj.id]: progress,
          }));
        });

        // 업로드 완료
        setFiles((prev) =>
          prev.map((f) =>
            f.id === fileObj.id ? { ...f, status: 'completed', progress: 100 } : f
          )
        );
      } catch (error) {
        console.error('업로드 오류:', error);
        setFiles((prev) =>
          prev.map((f) =>
            f.id === fileObj.id ? { ...f, status: 'failed' } : f
          )
        );
      }
    }

    setIsUploading(false);
    alert('업로드가 완료되었습니다.');
  };


  // 파일 크기 포맷
  const formatFileSize = (bytes) => {
    if (bytes === 0) return '0 Bytes';

    const k = 1024;
    const sizes = ['Bytes', 'KB', 'MB', 'GB'];
    const i = Math.floor(Math.log(bytes) / Math.log(k));

    return Math.round((bytes / Math.pow(k, i)) * 100) / 100 + ' ' + sizes[i];
  };

  // 상태별 텍스트
  const getStatusText = (status, progress) => {
    switch (status) {
      case 'uploading':
        return `${progress || 0}%`;
      case 'completed':
        return '완료';
      case 'failed':
        return '실패';
      default:
        return '대기';
    }
  };

  return (
    <div className="min-h-screen bg-[#050505]">
      {/* HOFLEX Navigation Bar */}
      <nav className="fixed top-0 left-0 right-0 z-50 bg-[#050505]/95 backdrop-blur-sm border-b border-zinc-800">
        <div className="max-w-7xl mx-auto px-4 sm:px-6 lg:px-8 py-4">
          <div className="flex items-center justify-between">
            <h1 className="font-daegu text-[#ccff00] text-3xl md:text-4xl font-black tracking-tighter">
              HOFLEX
            </h1>
            <div className="flex items-center gap-3">
              <button
                onClick={() => navigate('/videos')}
                className="px-4 py-2 border-2 border-zinc-700 text-zinc-400 hover:text-white hover:border-[#ccff00] hover:shadow-[0_0_15px_rgba(204,255,0,0.2)] transition-all text-xs uppercase tracking-widest"
              >
                영상 목록
              </button>
              <button
                onClick={logout}
                className="px-4 py-2 border-2 border-zinc-700 text-zinc-400 hover:text-white hover:border-[#ccff00] hover:shadow-[0_0_15px_rgba(204,255,0,0.2)] transition-all text-xs uppercase tracking-widest"
              >
                로그아웃
              </button>
            </div>
          </div>
        </div>
      </nav>

      {/* Main Content */}
      <div className="pt-24 pb-12 px-4 sm:px-6 lg:px-8">
        <div className="max-w-4xl mx-auto">
          {/* Header */}
          <div className="mb-12">
            <h2 className="font-daegu text-5xl md:text-7xl font-black text-white tracking-tighter mb-3 leading-none">
              동영상 업로드
            </h2>
            <div className="h-1.5 w-32 bg-[#ccff00] shadow-[0_0_20px_rgba(204,255,0,0.5)] mb-4"></div>
            <p className="text-zinc-500 text-sm uppercase tracking-widest">
              Video Upload
            </p>
          </div>

          {/* Info Section */}
          <div className="bg-zinc-900 border-2 border-zinc-800 p-6 mb-8">
            <h3 className="text-[#ccff00] text-lg font-bold mb-4 uppercase tracking-wider">
              업로드 안내
            </h3>
            <ul className="space-y-2 text-zinc-400">
              <li className="flex items-start gap-2">
                <span className="text-[#ccff00]">•</span>
                <span>지원 형식: MP4, AVI, MKV, MOV, WEBM</span>
              </li>
              <li className="flex items-start gap-2">
                <span className="text-[#ccff00]">•</span>
                <span>최대 파일 크기: 2GB</span>
              </li>
              <li className="flex items-start gap-2">
                <span className="text-[#ccff00]">•</span>
                <span>여러 파일을 한번에 선택하거나 드래그 앤 드롭할 수 있습니다</span>
              </li>
              <li className="flex items-start gap-2">
                <span className="text-[#ccff00]">•</span>
                <span>관리자 권한이 필요합니다</span>
              </li>
            </ul>
          </div>

          {/* Drop Zone */}
          <div
            className={`border-2 border-dashed transition-all duration-300 p-12 text-center cursor-pointer ${
              isDragging
                ? 'border-[#ccff00] bg-[#ccff00]/10'
                : 'border-zinc-700 bg-zinc-900/50 hover:border-zinc-600'
            }`}
            onDragOver={handleDragOver}
            onDragLeave={handleDragLeave}
            onDrop={handleDrop}
            onClick={() => fileInputRef.current?.click()}
          >
            <div className="text-6xl mb-4">🎬</div>
            <div className="text-white font-bold text-xl mb-2">
              파일을 드래그하거나 클릭하여 선택
            </div>
            <div className="text-zinc-500 text-sm">
              MP4, AVI, MKV, MOV 파일을 업로드할 수 있습니다
            </div>
          </div>

          <input
            ref={fileInputRef}
            type="file"
            className="hidden"
            multiple
            accept="video/*"
            onChange={handleFileSelect}
          />

          {/* File List */}
          {files.length > 0 && (
            <div className="mt-8 space-y-3">
              {files.map((fileObj) => (
                <div
                  key={fileObj.id}
                  className="bg-zinc-900 border-2 border-zinc-800 p-4 flex items-center gap-4"
                >
                  <div className="text-3xl">🎬</div>
                  <div className="flex-1 min-w-0">
                    <div className="text-white font-medium truncate">{fileObj.name}</div>
                    <div className="text-zinc-500 text-sm">{formatFileSize(fileObj.size)}</div>
                    {/* Progress Bar */}
                    <div className="mt-2 h-1 bg-zinc-800 rounded-full overflow-hidden">
                      <div
                        className="h-full bg-[#ccff00] transition-all duration-300"
                        style={{ width: `${uploadProgress[fileObj.id] || 0}%` }}
                      />
                    </div>
                  </div>
                  <div className="text-zinc-400 text-sm font-mono min-w-[60px] text-right">
                    {getStatusText(fileObj.status, uploadProgress[fileObj.id])}
                  </div>
                  <button
                    className="w-8 h-8 bg-red-600 text-white flex items-center justify-center hover:bg-red-700 transition-colors text-xl font-bold disabled:opacity-50 disabled:cursor-not-allowed"
                    onClick={() => removeFile(fileObj.id)}
                    disabled={fileObj.status === 'uploading'}
                  >
                    ×
                  </button>
                </div>
              ))}
            </div>
          )}

          {/* Action Buttons */}
          {files.length > 0 && (
            <div className="mt-8 flex gap-4">
              <button
                onClick={clearFiles}
                className="flex-1 px-6 py-3 border-2 border-zinc-700 text-zinc-400 hover:text-white hover:border-zinc-500 transition-all uppercase tracking-wider font-bold disabled:opacity-50 disabled:cursor-not-allowed"
                disabled={isUploading}
              >
                모두 제거
              </button>
              <button
                onClick={uploadFiles}
                className="flex-1 btn-neon text-lg disabled:opacity-50 disabled:cursor-not-allowed"
                disabled={isUploading}
              >
                {isUploading ? '업로드 중...' : '업로드 시작'}
              </button>
            </div>
          )}
        </div>
      </div>
    </div>
  );
};

export default Upload;
