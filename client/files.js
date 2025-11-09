// File Browser JavaScript

const API_BASE = 'http://localhost:8080/api';

// Load files on page load
window.addEventListener('DOMContentLoaded', loadFiles);

async function loadFiles() {
    const fileList = document.getElementById('fileList');
    const loading = document.getElementById('loading');
    const errorMessage = document.getElementById('errorMessage');

    try {
        const response = await fetch(`${API_BASE}/files`);
        const data = await response.json();

        loading.style.display = 'none';

        if (response.ok && data.success) {
            displayFiles(data.files, data.path);
            displayStats(data.files);
        } else {
            showError('파일 목록을 불러올 수 없습니다.');
        }
    } catch (error) {
        console.error('Error loading files:', error);
        loading.style.display = 'none';
        showError('서버에 연결할 수 없습니다.');
    }
}

function displayFiles(files, path) {
    const fileList = document.getElementById('fileList');
    const currentPath = document.getElementById('currentPath');

    currentPath.textContent = path || 'public';
    fileList.innerHTML = '';

    if (files.length === 0) {
        fileList.innerHTML = '<li style="color: #999; text-align: center; padding: 40px;">폴더가 비어있습니다</li>';
        return;
    }

    // Sort: directories first, then by name
    files.sort((a, b) => {
        if (a.type === 'directory' && b.type !== 'directory') return -1;
        if (a.type !== 'directory' && b.type === 'directory') return 1;
        return a.name.localeCompare(b.name);
    });

    files.forEach(file => {
        const li = document.createElement('li');
        li.className = 'file-item';

        const icon = file.type === 'directory' ? '📁' : getFileIcon(file.name);
        const iconClass = file.type === 'directory' ? 'directory' : 'file';
        const size = file.type === 'directory' ? '' : formatFileSize(file.size);

        li.innerHTML = `
            <div class="file-icon ${iconClass}">${icon}</div>
            <div class="file-info">
                <div class="file-name">${file.name}</div>
                <div class="file-meta">${file.type === 'directory' ? 'Directory' : 'File'}</div>
            </div>
            ${size ? `<div class="file-size">${size}</div>` : ''}
        `;

        fileList.appendChild(li);
    });
}

function displayStats(files) {
    const stats = document.getElementById('stats');

    const totalFiles = files.filter(f => f.type !== 'directory').length;
    const totalDirs = files.filter(f => f.type === 'directory').length;
    const totalSize = files.reduce((sum, f) => sum + (f.size || 0), 0);

    stats.innerHTML = `
        <div class="stat-card">
            <div class="stat-value">${totalFiles}</div>
            <div class="stat-label">파일</div>
        </div>
        <div class="stat-card">
            <div class="stat-value">${totalDirs}</div>
            <div class="stat-label">폴더</div>
        </div>
        <div class="stat-card">
            <div class="stat-value">${formatFileSize(totalSize)}</div>
            <div class="stat-label">전체 크기</div>
        </div>
    `;
}

function getFileIcon(filename) {
    const ext = filename.split('.').pop().toLowerCase();

    const icons = {
        'mp4': '🎬',
        'avi': '🎬',
        'mkv': '🎬',
        'mov': '🎬',
        'jpg': '🖼️',
        'jpeg': '🖼️',
        'png': '🖼️',
        'gif': '🖼️',
        'mp3': '🎵',
        'wav': '🎵',
        'txt': '📄',
        'pdf': '📕',
        'doc': '📘',
        'docx': '📘',
        'xls': '📊',
        'xlsx': '📊',
        'zip': '📦',
        'rar': '📦',
        'sql': '💾',
    };

    return icons[ext] || '📄';
}

function formatFileSize(bytes) {
    if (bytes === 0) return '0 B';

    const units = ['B', 'KB', 'MB', 'GB', 'TB'];
    const k = 1024;
    const i = Math.floor(Math.log(bytes) / Math.log(k));

    return (bytes / Math.pow(k, i)).toFixed(2) + ' ' + units[i];
}

function showError(message) {
    const errorMessage = document.getElementById('errorMessage');
    errorMessage.textContent = message;
    errorMessage.style.display = 'block';
}

function logout() {
    localStorage.clear();
    window.location.href = 'index.html';
}
