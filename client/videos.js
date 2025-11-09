// Videos List JavaScript

const API_BASE = 'http://localhost:8080/api';

// Check authentication
if (!localStorage.getItem('userId')) {
    window.location.href = 'index.html';
}

// Display username
document.getElementById('username').textContent = localStorage.getItem('username');

// Check admin status and show/hide upload button
const isAdmin = localStorage.getItem('isAdmin') === 'true';
window.addEventListener('DOMContentLoaded', () => {
    // Show upload button only for admin users
    const uploadLink = document.querySelector('a[href="upload.html"]');
    if (uploadLink) {
        uploadLink.style.display = isAdmin ? 'inline-block' : 'none';
    }

    loadVideos();
});

async function loadVideos() {
    const videoGrid = document.getElementById('videoGrid');
    const loading = document.getElementById('loading');
    const errorMessage = document.getElementById('errorMessage');

    try {
        // Load videos
        const response = await fetch(`${API_BASE}/videos`, {
            headers: {
                'Authorization': localStorage.getItem('sessionId')
            }
        });

        const data = await response.json();

        loading.style.display = 'none';

        if (response.ok && data.success) {
            // Load watch history for progress bars
            const watchHistory = await loadWatchHistory();

            // Display continue watching section
            displayContinueWatching(data.videos, watchHistory);

            // Display all videos
            displayVideos(data.videos, watchHistory);
        } else {
            showError('Failed to load videos');
        }
    } catch (error) {
        console.error('Error loading videos:', error);
        loading.style.display = 'none';
        showError('Unable to connect to server');

        // Show demo videos for testing
        displayDemoVideos();
    }
}

async function loadWatchHistory() {
    try {
        const response = await fetch(`${API_BASE}/watch-history/${localStorage.getItem('userId')}`, {
            headers: {
                'Authorization': localStorage.getItem('sessionId')
            }
        });

        if (response.ok) {
            const data = await response.json();
            return data.history || [];
        }
    } catch (error) {
        console.error('Error loading watch history:', error);
    }
    return [];
}

function displayContinueWatching(videos, watchHistory = []) {
    const continueWatchingSection = document.getElementById('continueWatchingSection');
    const continueWatchingGrid = document.getElementById('continueWatchingGrid');
    continueWatchingGrid.innerHTML = '';

    // Filter videos that have watch progress but are not completed (< 95%)
    const incompleteVideos = videos.filter(video => {
        const watchData = watchHistory.find(h => h.video_id === video.id);
        if (!watchData || !video.duration) return false;

        const progressPercent = (watchData.watch_position / video.duration) * 100;
        return progressPercent > 1 && progressPercent < 95; // Between 1% and 95%
    }).sort((a, b) => {
        // Sort by most recently watched
        const watchA = watchHistory.find(h => h.video_id === a.id);
        const watchB = watchHistory.find(h => h.video_id === b.id);
        return new Date(watchB.watch_date) - new Date(watchA.watch_date);
    });

    if (incompleteVideos.length > 0) {
        continueWatchingSection.style.display = 'block';

        incompleteVideos.forEach(video => {
            const watchData = watchHistory.find(h => h.video_id === video.id);
            const card = createVideoCard(video, watchData, true);
            continueWatchingGrid.appendChild(card);
        });
    } else {
        continueWatchingSection.style.display = 'none';
    }
}

function displayVideos(videos, watchHistory = []) {
    const videoGrid = document.getElementById('videoGrid');
    videoGrid.innerHTML = '';

    videos.forEach(video => {
        const watchData = watchHistory.find(h => h.video_id === video.id);
        const card = createVideoCard(video, watchData, false);
        videoGrid.appendChild(card);
    });
}

function displayDemoVideos() {
    const demoVideos = [
        { id: 1, title: 'Sample Video 1', description: 'This is a sample video description', duration: 600, thumbnail: null },
        { id: 2, title: 'Sample Video 2', description: 'Another sample video', duration: 900, thumbnail: null },
        { id: 3, title: 'Sample Video 3', description: 'Third sample video', duration: 1200, thumbnail: null }
    ];

    displayVideos(demoVideos);
}

function createVideoCard(video, watchData = null, showContinueWatching = false) {
    const card = document.createElement('div');
    card.className = 'video-card';
    card.onclick = () => playVideo(video.id);

    // Calculate progress percentage
    const progressPercent = watchData && video.duration > 0
        ? (watchData.watch_position / video.duration) * 100
        : 0;

    // Format remaining time
    const remainingTime = watchData && video.duration > 0
        ? formatDuration(video.duration - watchData.watch_position)
        : '';

    // Build thumbnail with progress bar
    const thumbnailPath = video.thumbnail_path || `public/thumbnails/${video.title}.jpg`;
    const thumbnailHTML = `
        <div class="video-thumbnail">
            <img src="http://localhost:8080/${thumbnailPath}"
                 alt="${video.title}"
                 onerror="this.onerror=null; this.src='data:image/svg+xml,%3Csvg xmlns=%22http://www.w3.org/2000/svg%22 viewBox=%220 0 300 169%22%3E%3Crect fill=%22%232F2F2F%22 width=%22300%22 height=%22169%22/%3E%3Ctext fill=%22%23808080%22 x=%2250%25%22 y=%2250%25%22 dominant-baseline=%22middle%22 text-anchor=%22middle%22 font-family=%22Arial%22 font-size=%2248%22%3E▶%3C/text%3E%3C/svg%3E';">
            ${progressPercent > 0 ? `
            <div class="video-progress-bar">
                <div class="video-progress-fill" style="width: ${progressPercent}%"></div>
            </div>
            ` : ''}
            ${showContinueWatching && progressPercent > 0 ? `
            <div class="continue-watching-badge">
                <svg width="16" height="16" viewBox="0 0 16 16" fill="white">
                    <path d="M8 2a6 6 0 1 1 0 12A6 6 0 0 1 8 2zm0 1a5 5 0 1 0 0 10A5 5 0 0 0 8 3zm-.5 7.5l4-3-4-3v6z"/>
                </svg>
                이어보기
            </div>
            ` : ''}
            <div class="video-duration-badge">${formatDuration(video.duration)}</div>
        </div>
    `;

    const progressInfo = showContinueWatching && progressPercent > 0
        ? `<div class="progress-info">${Math.floor(progressPercent)}% 시청 · ${remainingTime} 남음</div>`
        : '';

    // Add admin buttons for admin users
    const adminButtons = isAdmin ? `
        <button class="rename-video-btn" onclick="event.stopPropagation(); renameVideo(${video.id}, '${escapeHtml(video.title)}');" title="Rename video">
            ✏️
        </button>
        <button class="delete-video-btn" onclick="event.stopPropagation(); deleteVideo(${video.id}, '${escapeHtml(video.title)}');" title="Delete video">
            ×
        </button>
    ` : '';

    card.innerHTML = `
        ${thumbnailHTML}
        <div class="video-card-content">
            <h3>${video.title}</h3>
            <p>${video.description || 'No description available'}</p>
            ${progressInfo}
        </div>
        ${adminButtons}
    `;

    return card;
}

async function renameVideo(videoId, currentTitle) {
    const newTitle = prompt('새로운 제목을 입력하세요:', currentTitle);

    if (!newTitle || newTitle === currentTitle) {
        return;
    }

    try {
        const response = await fetch(`${API_BASE}/video/${videoId}/rename`, {
            method: 'PUT',
            headers: {
                'Authorization': localStorage.getItem('sessionId'),
                'Content-Type': 'application/json'
            },
            body: JSON.stringify({ title: newTitle })
        });

        const data = await response.json();

        if (response.ok && data.success) {
            alert('영상 제목이 성공적으로 변경되었습니다.');
            loadVideos();
        } else {
            alert('제목 변경에 실패했습니다: ' + (data.message || '알 수 없는 오류'));
        }
    } catch (error) {
        console.error('Error renaming video:', error);
        alert('서버와 연결할 수 없습니다.');
    }
}

async function deleteVideo(videoId, videoTitle) {
    if (!confirm(`정말로 "${videoTitle}" 영상을 삭제하시겠습니까?\n\n이 작업은 되돌릴 수 없으며, 파일과 데이터베이스에서 완전히 제거됩니다.`)) {
        return;
    }

    try {
        const response = await fetch(`${API_BASE}/video/${videoId}`, {
            method: 'DELETE',
            headers: {
                'Authorization': localStorage.getItem('sessionId')
            }
        });

        const data = await response.json();

        if (response.ok && data.success) {
            alert('영상이 성공적으로 삭제되었습니다.');
            // Reload videos
            loadVideos();
        } else {
            alert('영상 삭제에 실패했습니다: ' + (data.message || '알 수 없는 오류'));
        }
    } catch (error) {
        console.error('Error deleting video:', error);
        alert('서버와 연결할 수 없습니다.');
    }
}

function escapeHtml(text) {
    const map = {
        '&': '&amp;',
        '<': '&lt;',
        '>': '&gt;',
        '"': '&quot;',
        "'": '&#039;'
    };
    return text.replace(/[&<>"']/g, m => map[m]);
}

function formatDuration(seconds) {
    const hours = Math.floor(seconds / 3600);
    const minutes = Math.floor((seconds % 3600) / 60);
    const secs = seconds % 60;

    if (hours > 0) {
        return `${hours}:${String(minutes).padStart(2, '0')}:${String(secs).padStart(2, '0')}`;
    }
    return `${minutes}:${String(secs).padStart(2, '0')}`;
}

function playVideo(videoId) {
    window.location.href = `player.html?id=${videoId}`;
}

function showError(message) {
    const errorMessage = document.getElementById('errorMessage');
    errorMessage.textContent = message;
    errorMessage.classList.add('show');
}

function logout() {
    localStorage.clear();
    window.location.href = 'index.html';
}
