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
  const [youtubeUrl, setYoutubeUrl] = useState('');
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
        console.error('Upload error:', error);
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

  // YouTube 다운로드 및 업로드
  const downloadYouTube = async () => {
    if (!youtubeUrl.trim()) {
      alert('YouTube 링크를 입력해주세요.');
      return;
    }

    if (!youtubeUrl.includes('youtube.com') && !youtubeUrl.includes('youtu.be')) {
      alert('올바른 YouTube 링크를 입력해주세요.');
      return;
    }

    setIsUploading(true);

    try {
      await uploadAPI.uploadYouTube(youtubeUrl, (progress) => {
        console.log('YouTube download progress:', progress);
      });

      alert('YouTube 영상이 성공적으로 업로드되었습니다.');
      setYoutubeUrl('');
    } catch (error) {
      console.error('YouTube upload error:', error);
      alert('YouTube 업로드에 실패했습니다: ' + (error.response?.data?.message || error.message));
    }

    setIsUploading(false);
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
          <h1>OTT Streaming - Upload</h1>
          <div className="nav-user">
            <button onClick={() => navigate('/videos')} className="btn-secondary">
              Back to Videos
            </button>
            <button onClick={logout} className="btn-secondary">
              Logout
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
              <li>지원 형식: MP4, AVI, MKV, MOV</li>
              <li>최대 파일 크기: 2GB</li>
              <li>여러 파일을 한번에 선택하거나 드래그 앤 드롭할 수 있습니다</li>
              <li>YouTube 링크를 입력하면 자동으로 다운로드하여 업로드합니다</li>
            </ul>
          </div>

          {/* YouTube 링크 업로드 */}
          <div className="info-section" style={{ marginBottom: '20px' }}>
            <h3>🎥 YouTube 링크로 업로드</h3>
            <div style={{ display: 'flex', gap: '10px', alignItems: 'center' }}>
              <input
                type="text"
                value={youtubeUrl}
                onChange={(e) => setYoutubeUrl(e.target.value)}
                placeholder="YouTube 링크를 입력하세요 (예: https://www.youtube.com/watch?v=...)"
                style={{
                  flex: 1,
                  padding: '12px',
                  borderRadius: '5px',
                  border: '1px solid #444',
                  background: 'rgba(30,30,30,0.8)',
                  color: 'white',
                  fontSize: '1rem',
                }}
                disabled={isUploading}
              />
              <button
                onClick={downloadYouTube}
                className="btn-primary"
                style={{ padding: '12px 24px', whiteSpace: 'nowrap' }}
                disabled={isUploading}
              >
                다운로드 & 업로드
              </button>
            </div>
            <p style={{ color: '#999', fontSize: '0.9rem', marginTop: '10px' }}>
              ⚠ YouTube 다운로드는 서버에서 처리됩니다. 영상 길이에 따라 시간이 걸릴 수 있습니다.
            </p>
          </div>

          <div style={{ textAlign: 'center', margin: '20px 0', color: '#666', fontSize: '1.2rem' }}>
            또는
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
