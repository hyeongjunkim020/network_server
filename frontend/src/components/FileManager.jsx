// 파일 관리자 컴포넌트
import { useState, useEffect } from 'react';
import { useNavigate } from 'react-router-dom';
import { fileAPI } from '../services/api';
import { logout } from '../services/auth';

const FileManager = () => {
  const navigate = useNavigate();
  const [files, setFiles] = useState([]);
  const [stats, setStats] = useState(null);
  const [currentPath, setCurrentPath] = useState('public');
  const [loading, setLoading] = useState(true);
  const [error, setError] = useState('');

  // 컴포넌트 마운트 시 파일 목록 및 통계 로드
  useEffect(() => {
    loadFiles();
    loadStats();
  }, [currentPath]);

  // 파일 목록 로드
  const loadFiles = async () => {
    try {
      setLoading(true);
      const response = await fileAPI.listFiles(currentPath);

      if (response.data.success) {
        setFiles(response.data.files || []);
      }

      setLoading(false);
    } catch (err) {
      console.error('Error loading files:', err);
      setError('파일 목록을 불러오는 중 오류가 발생했습니다.');
      setLoading(false);
    }
  };

  // 파일 통계 로드
  const loadStats = async () => {
    try {
      const response = await fileAPI.getStats();

      if (response.data.success) {
        setStats(response.data.stats);
      }
    } catch (err) {
      console.error('Error loading stats:', err);
    }
  };

  // 파일 크기 포맷
  const formatFileSize = (bytes) => {
    if (bytes === 0) return '0 Bytes';

    const k = 1024;
    const sizes = ['Bytes', 'KB', 'MB', 'GB'];
    const i = Math.floor(Math.log(bytes) / Math.log(k));

    return Math.round((bytes / Math.pow(k, i)) * 100) / 100 + ' ' + sizes[i];
  };

  // 파일 아이콘 가져오기
  const getFileIcon = (file) => {
    if (file.isDirectory) {
      return '📁';
    }

    const ext = file.name.split('.').pop().toLowerCase();
    const videoExts = ['mp4', 'avi', 'mkv', 'mov', 'wmv', 'flv'];
    const imageExts = ['jpg', 'jpeg', 'png', 'gif', 'bmp', 'svg'];

    if (videoExts.includes(ext)) return '🎬';
    if (imageExts.includes(ext)) return '🖼️';
    return '📄';
  };

  // 디렉토리 클릭 핸들러
  const handleDirectoryClick = (dirName) => {
    setCurrentPath(`${currentPath}/${dirName}`);
  };

  return (
    <>
      <nav className="navbar">
        <div className="nav-container">
          <h1>OTT Streaming - File Browser</h1>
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
        {/* 통계 카드 */}
        {stats && (
          <div className="stats">
            <div className="stat-card">
              <div className="stat-value">{stats.totalVideos || 0}</div>
              <div className="stat-label">Total Videos</div>
            </div>
            <div className="stat-card">
              <div className="stat-value">{formatFileSize(stats.totalSize || 0)}</div>
              <div className="stat-label">Total Size</div>
            </div>
            <div className="stat-card">
              <div className="stat-value">{stats.totalFiles || 0}</div>
              <div className="stat-label">Total Files</div>
            </div>
          </div>
        )}

        {/* 파일 브라우저 */}
        <div className="file-browser">
          <div className="breadcrumb">
            <span>📁</span>
            <span className="breadcrumb-item">{currentPath}</span>
          </div>
          <h2>파일 목록</h2>

          {loading ? (
            <div className="loading">파일 목록을 불러오는 중...</div>
          ) : (
            <ul className="file-list">
              {files.map((file, index) => (
                <li
                  key={index}
                  className="file-item"
                  onClick={() => file.isDirectory && handleDirectoryClick(file.name)}
                  style={{ cursor: file.isDirectory ? 'pointer' : 'default' }}
                >
                  <div className={`file-icon ${file.isDirectory ? 'directory' : ''}`}>
                    {getFileIcon(file)}
                  </div>
                  <div className="file-info">
                    <div className="file-name">{file.name}</div>
                    <div className="file-meta">
                      {file.isDirectory ? 'Directory' : 'File'}
                      {file.modified && ` • ${new Date(file.modified).toLocaleDateString('ko-KR')}`}
                    </div>
                  </div>
                  {!file.isDirectory && file.size && (
                    <span className="file-size">{formatFileSize(file.size)}</span>
                  )}
                </li>
              ))}
            </ul>
          )}

          {error && <div className="error-message show">{error}</div>}
        </div>
      </div>
    </>
  );
};

export default FileManager;
