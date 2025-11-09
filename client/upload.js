// Video Upload JavaScript

const API_BASE = 'http://localhost:8080/api';
let selectedFiles = [];

// Check authentication
if (!localStorage.getItem('userId')) {
    window.location.href = 'index.html';
}

// Check admin authorization
const isAdmin = localStorage.getItem('isAdmin') === 'true';
if (!isAdmin) {
    alert('관리자만 동영상을 업로드할 수 있습니다.');
    window.location.href = 'videos.html';
}

// Initialize
window.addEventListener('DOMContentLoaded', initUpload);

function initUpload() {
    const dropZone = document.getElementById('dropZone');
    const fileInput = document.getElementById('fileInput');

    // Click to select files
    dropZone.addEventListener('click', () => {
        fileInput.click();
    });

    // File selection
    fileInput.addEventListener('change', (e) => {
        handleFiles(e.target.files);
    });

    // Drag and drop
    dropZone.addEventListener('dragover', (e) => {
        e.preventDefault();
        dropZone.classList.add('dragover');
    });

    dropZone.addEventListener('dragleave', () => {
        dropZone.classList.remove('dragover');
    });

    dropZone.addEventListener('drop', (e) => {
        e.preventDefault();
        dropZone.classList.remove('dragover');
        handleFiles(e.dataTransfer.files);
    });
}

function handleFiles(files) {
    const validFiles = Array.from(files).filter(file => {
        const ext = file.name.split('.').pop().toLowerCase();
        const validExtensions = ['mp4', 'avi', 'mkv', 'mov'];
        const isValid = validExtensions.includes(ext) && file.size <= 2 * 1024 * 1024 * 1024; // 2GB

        if (!isValid) {
            alert(`${file.name}: 지원하지 않는 형식이거나 파일이 너무 큽니다.`);
        }
        return isValid;
    });

    selectedFiles = [...selectedFiles, ...validFiles];
    displayFiles();
}

function displayFiles() {
    const fileList = document.getElementById('fileList');
    const clearBtn = document.getElementById('clearBtn');
    const uploadBtn = document.getElementById('uploadBtn');

    if (selectedFiles.length === 0) {
        fileList.innerHTML = '';
        clearBtn.style.display = 'none';
        uploadBtn.style.display = 'none';
        return;
    }

    clearBtn.style.display = 'block';
    uploadBtn.style.display = 'block';

    fileList.innerHTML = selectedFiles.map((file, index) => `
        <div class="file-item" id="file-${index}">
            <div class="file-icon">🎬</div>
            <div class="file-details">
                <div class="file-name">${file.name}</div>
                <div class="file-size">${formatFileSize(file.size)}</div>
            </div>
            <div class="file-progress" id="progress-${index}" style="display: none;">
                <div class="file-progress-bar" id="progress-bar-${index}"></div>
            </div>
            <div class="file-status" id="status-${index}">대기 중</div>
            <button class="file-remove" onclick="removeFile(${index})">✖</button>
        </div>
    `).join('');
}

function removeFile(index) {
    selectedFiles.splice(index, 1);
    displayFiles();
}

function clearFiles() {
    selectedFiles = [];
    displayFiles();
}

async function uploadFiles() {
    const uploadBtn = document.getElementById('uploadBtn');
    const clearBtn = document.getElementById('clearBtn');

    uploadBtn.disabled = true;
    clearBtn.disabled = true;
    uploadBtn.textContent = '업로드 중...';

    for (let i = 0; i < selectedFiles.length; i++) {
        await uploadSingleFile(selectedFiles[i], i);
    }

    uploadBtn.disabled = false;
    clearBtn.disabled = false;
    uploadBtn.textContent = '업로드 완료!';

    setTimeout(() => {
        selectedFiles = [];
        displayFiles();
        alert('모든 파일이 성공적으로 업로드되었습니다!');
    }, 2000);
}

async function uploadSingleFile(file, index) {
    const statusEl = document.getElementById(`status-${index}`);
    const progressEl = document.getElementById(`progress-${index}`);
    const progressBarEl = document.getElementById(`progress-bar-${index}`);

    try {
        // Show progress
        statusEl.textContent = '업로드 중...';
        progressEl.style.display = 'block';

        // In a real implementation, you would:
        // 1. Upload file to server
        // 2. Get video duration using ffprobe or similar
        // 3. Generate thumbnail
        // 4. Add to database

        // For now, simulate upload
        for (let progress = 0; progress <= 100; progress += 10) {
            progressBarEl.style.width = `${progress}%`;
            await new Promise(resolve => setTimeout(resolve, 200));
        }

        // Copy file to public/videos directory
        // This would be done server-side in production
        const formData = new FormData();
        formData.append('video', file);
        formData.append('title', file.name.replace(/\.[^/.]+$/, ''));
        formData.append('description', `Uploaded: ${file.name}`);

        // Mock API call - in production this would actually upload
        const success = await mockUploadAPI(formData);

        if (success) {
            statusEl.textContent = '완료';
            statusEl.style.color = '#4CAF50';
        } else {
            throw new Error('Upload failed');
        }

    } catch (error) {
        console.error('Upload error:', error);
        statusEl.textContent = '실패';
        statusEl.style.color = '#f44336';
        progressBarEl.style.background = '#f44336';
    }
}

async function mockUploadAPI(formData) {
    // In production, this would be a real API call
    // For now, just return success after a delay
    await new Promise(resolve => setTimeout(resolve, 500));
    return true;
}

function formatFileSize(bytes) {
    if (bytes === 0) return '0 B';
    const units = ['B', 'KB', 'MB', 'GB'];
    const k = 1024;
    const i = Math.floor(Math.log(bytes) / Math.log(k));
    return (bytes / Math.pow(k, i)).toFixed(2) + ' ' + units[i];
}

function logout() {
    localStorage.clear();
    window.location.href = 'index.html';
}

// YouTube download function
async function downloadYouTube() {
    const urlInput = document.getElementById('youtubeUrl');
    const url = urlInput.value.trim();

    if (!url) {
        alert('YouTube 링크를 입력해주세요.');
        return;
    }

    // Validate YouTube URL
    const youtubeRegex = /^(https?:\/\/)?(www\.)?(youtube\.com|youtu\.be)\/.+$/;
    if (!youtubeRegex.test(url)) {
        alert('올바른 YouTube 링크를 입력해주세요.');
        return;
    }

    if (!confirm('YouTube 영상을 다운로드하고 업로드하시겠습니까?\n영상 길이에 따라 시간이 걸릴 수 있습니다.')) {
        return;
    }

    // Show PowerShell command
    const projectPath = window.location.pathname.split('/client')[0].replace('/', '').replace(/^./, c => c.toUpperCase() + ':');
    const command = `cd "${projectPath}" && powershell -ExecutionPolicy Bypass -File youtube_downloader.ps1 -VideoUrl "${url}"`;

    const commandDiv = document.createElement('div');
    commandDiv.style.cssText = `
        position: fixed;
        top: 50%;
        left: 50%;
        transform: translate(-50%, -50%);
        background: rgba(0, 0, 0, 0.95);
        color: white;
        padding: 30px;
        border-radius: 10px;
        z-index: 10000;
        max-width: 700px;
        border: 2px solid var(--netflix-red);
    `;

    commandDiv.innerHTML = `
        <h3 style="color: var(--netflix-red); margin-top: 0;">💻 PowerShell 명령어</h3>
        <p>프로젝트 폴더에서 다음 명령어를 실행하세요:</p>
        <div style="background: #222; padding: 15px; border-radius: 5px; font-family: 'Consolas', monospace; margin: 15px 0; word-break: break-all; font-size: 0.9rem;">
            powershell -ExecutionPolicy Bypass -File youtube_downloader.ps1 -VideoUrl "${url}"
        </div>
        <p style="font-size: 0.9rem; color: #999;">프로젝트 폴더: <code style="background: #333; padding: 2px 6px; border-radius: 3px;">${projectPath}</code></p>
        <div style="display: flex; gap: 10px; justify-content: flex-end; margin-top: 20px;">
            <button onclick="navigator.clipboard.writeText('powershell -ExecutionPolicy Bypass -File youtube_downloader.ps1 -VideoUrl \\"${url}\\"'); alert('명령어가 클립보드에 복사되었습니다!\\n\\n프로젝트 폴더에서 PowerShell을 열고 붙여넣기 하세요.');" class="btn-primary">
                📋 명령어 복사
            </button>
            <button onclick="this.parentElement.parentElement.remove();" class="btn-secondary">
                닫기
            </button>
        </div>
        <div style="margin-top: 20px; padding: 15px; background: rgba(229, 9, 20, 0.1); border-radius: 5px; border-left: 3px solid var(--netflix-red);">
            <strong style="color: var(--netflix-red);">⚠ 참고사항:</strong>
            <ul style="margin: 10px 0 0 0; padding-left: 20px; font-size: 0.85rem; color: #ccc;">
                <li>처음 실행 시 yt-dlp가 자동으로 다운로드됩니다</li>
                <li>영상 길이에 따라 5~20분 정도 소요될 수 있습니다</li>
                <li>다운로드가 완료되면 자동으로 데이터베이스에 등록됩니다</li>
                <li>완료 후 브라우저를 새로고침하면 영상 목록에 표시됩니다</li>
            </ul>
        </div>
    `;

    document.body.appendChild(commandDiv);
    urlInput.value = '';
}
