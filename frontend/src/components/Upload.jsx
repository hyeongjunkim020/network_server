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
    <>
      <nav className="navbar">
        <div className="nav-container">
          <h1>OTT 스트리밍 - 업로드</h1>
          <div className="nav-user">
            <button onClick={() => navigate('/videos')} className="btn-secondary">
              영상 목록으로
            </button>
            <button onClick={logout} className="btn-secondary">
              로그아웃
            </button>
          </div>
        </div>
      </nav>

      <div className="container">
        <div className="upload-container">
          <h2>동영상 업로드</h2>

          {/* 업로드 안내 */}
          <div className="info-section">
            <h3>📋 업로드 안내</h3>
            <ul>
              <li>지원 형식: MP4, AVI, MKV, MOV, WEBM</li>
              <li>최대 파일 크기: 2GB</li>
              <li>여러 파일을 한번에 선택하거나 드래그 앤 드롭할 수 있습니다</li>
              <li>관리자 권한이 필요합니다</li>
            </ul>
          </div>

          {/* 드롭 존 */}
          <div
            className={`drop-zone ${isDragging ? 'dragover' : ''}`}
            onDragOver={handleDragOver}
            onDragLeave={handleDragLeave}
            onDrop={handleDrop}
            onClick={() => fileInputRef.current?.click()}
          >
            <div className="drop-zone-icon">🎬</div>
            <div className="drop-zone-text">
              <strong>파일을 드래그하거나 클릭하여 선택</strong>
              <br />
              MP4, AVI, MKV, MOV 파일을 업로드할 수 있습니다
            </div>
          </div>

          <input
            ref={fileInputRef}
            type="file"
            className="file-input"
            multiple
            accept="video/*"
            onChange={handleFileSelect}
          />

          {/* 파일 목록 */}
          {files.length > 0 && (
            <div className="file-list">
              {files.map((fileObj) => (
                <div key={fileObj.id} className="file-item">
                  <div className="file-icon">🎬</div>
                  <div className="file-details">
                    <div className="file-name">{fileObj.name}</div>
                    <div className="file-size">{formatFileSize(fileObj.size)}</div>
                  </div>
                  <div className="file-progress">
                    <div
                      className="file-progress-bar"
                      style={{ width: `${uploadProgress[fileObj.id] || 0}%` }}
                    />
                  </div>
                  <div className="file-status">
                    {getStatusText(fileObj.status, uploadProgress[fileObj.id])}
                  </div>
                  <button
                    className="file-remove"
                    onClick={() => removeFile(fileObj.id)}
                    disabled={fileObj.status === 'uploading'}
                  >
                    ×
                  </button>
                </div>
              ))}
            </div>
          )}

          {/* 업로드 액션 버튼 */}
          {files.length > 0 && (
            <div className="upload-actions">
              <button
                onClick={clearFiles}
                className="btn-secondary"
                disabled={isUploading}
              >
                모두 제거
              </button>
              <button
                onClick={uploadFiles}
                className="btn-primary"
                disabled={isUploading}
              >
                {isUploading ? '업로드 중...' : '업로드 시작'}
              </button>
            </div>
          )}
        </div>
      </div>
    </>
  );
};

export default Upload;
