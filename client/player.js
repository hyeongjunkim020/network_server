// Video Player JavaScript

const API_BASE = 'http://localhost:8080/api';

// Check authentication
if (!localStorage.getItem('userId')) {
    window.location.href = 'index.html';
}

// Get video ID from URL
const urlParams = new URLSearchParams(window.location.search);
const videoId = urlParams.get('id');

if (!videoId) {
    window.location.href = 'videos.html';
}

let currentVideo = null;
let savedPosition = 0;

// Load video on page load
window.addEventListener('DOMContentLoaded', loadVideo);

async function loadVideo() {
    try {
        // Get video info
        const response = await fetch(`${API_BASE}/video/${videoId}`, {
            headers: {
                'Authorization': localStorage.getItem('sessionId')
            }
        });

        const data = await response.json();

        if (response.ok && data.success) {
            currentVideo = data.video;
            displayVideoInfo(currentVideo);

            // Check for saved watch position
            if (data.watchPosition > 0) {
                savedPosition = data.watchPosition;
                showResumeDialog();
            } else {
                startFromBeginning();
            }
        } else {
            // Demo mode
            loadDemoVideo();
        }
    } catch (error) {
        console.error('Error loading video:', error);
        loadDemoVideo();
    }
}

function loadDemoVideo() {
    currentVideo = {
        id: videoId,
        title: `Sample Video ${videoId}`,
        description: 'This is a demo video. In production, this would play actual video content.',
        duration: 600,
        filePath: `/videos/sample${videoId}.mp4`
    };

    displayVideoInfo(currentVideo);
    startFromBeginning();
}

function displayVideoInfo(video) {
    document.getElementById('videoTitle').textContent = video.title;
    document.getElementById('videoDescription').textContent = video.description || '영상에 대한 설명이 없습니다.';
    document.getElementById('videoDurationMeta').textContent = formatDuration(video.duration);

    // Upload date (assuming current date for demo)
    const uploadDate = new Date(video.upload_date || Date.now());
    document.getElementById('uploadDate').textContent = uploadDate.toLocaleDateString('ko-KR');

    // View count
    document.getElementById('viewCount').textContent = (video.view_count || 0).toLocaleString();

    // Set video source
    const videoPlayer = document.getElementById('videoPlayer');
    const videoSource = document.getElementById('videoSource');

    // Use file_path from database or construct path
    const videoPath = video.file_path || video.filePath || `public/videos/${video.title}.mp4`;
    videoSource.src = `http://localhost:8080/${videoPath}`;
    videoPlayer.load();

    // Load all videos for episodes section
    loadAllEpisodes();
}

function showResumeDialog() {
    const dialog = document.getElementById('resumeDialog');
    const resumePos = document.getElementById('resumePosition');
    const totalDur = document.getElementById('totalDuration');
    const progressBar = document.getElementById('resumeProgressBar');

    // Format and display times
    resumePos.textContent = formatTime(savedPosition);
    totalDur.textContent = formatTime(currentVideo.duration);

    // Calculate and display progress
    const progressPercent = (savedPosition / currentVideo.duration) * 100;
    progressBar.style.width = `${progressPercent}%`;

    dialog.style.display = 'block';
}

function formatTime(seconds) {
    const hours = Math.floor(seconds / 3600);
    const minutes = Math.floor((seconds % 3600) / 60);
    const secs = Math.floor(seconds % 60);

    if (hours > 0) {
        return `${hours}:${minutes.toString().padStart(2, '0')}:${secs.toString().padStart(2, '0')}`;
    }
    return `${minutes}:${secs.toString().padStart(2, '0')}`;
}

function resumeVideo() {
    document.getElementById('resumeDialog').style.display = 'none';
    const videoPlayer = document.getElementById('videoPlayer');
    videoPlayer.currentTime = savedPosition;
    videoPlayer.play();
    setupVideoTracking();
}

function startFromBeginning() {
    document.getElementById('resumeDialog').style.display = 'none';
    const videoPlayer = document.getElementById('videoPlayer');
    videoPlayer.currentTime = 0;
    videoPlayer.play();
    setupVideoTracking();
}

function setupVideoTracking() {
    const videoPlayer = document.getElementById('videoPlayer');

    // Update current time display
    videoPlayer.addEventListener('timeupdate', () => {
        document.getElementById('currentTime').textContent = formatTime(videoPlayer.currentTime);
    });

    // Save watch position every 10 seconds
    setInterval(() => {
        if (!videoPlayer.paused) {
            saveWatchPosition(Math.floor(videoPlayer.currentTime));
        }
    }, 10000);

    // Save on pause
    videoPlayer.addEventListener('pause', () => {
        saveWatchPosition(Math.floor(videoPlayer.currentTime));
    });

    // Save before leaving page
    window.addEventListener('beforeunload', () => {
        saveWatchPosition(Math.floor(videoPlayer.currentTime));
    });

    // Load recommendations when video ends
    videoPlayer.addEventListener('ended', () => {
        saveWatchPosition(Math.floor(videoPlayer.currentTime));
        loadRecommendations();
    });
}

async function saveWatchPosition(position) {
    try {
        await fetch(`${API_BASE}/watch-history`, {
            method: 'POST',
            headers: {
                'Content-Type': 'application/json',
                'Authorization': localStorage.getItem('sessionId')
            },
            body: JSON.stringify({
                userId: localStorage.getItem('userId'),
                videoId: videoId,
                position: position
            })
        });
    } catch (error) {
        console.error('Error saving watch position:', error);
    }
}

function formatDuration(seconds) {
    const hours = Math.floor(seconds / 3600);
    const minutes = Math.floor((seconds % 3600) / 60);
    const secs = seconds % 60;

    if (hours > 0) {
        return `${hours}h ${minutes}m ${secs}s`;
    }
    return `${minutes}m ${secs}s`;
}

function logout() {
    localStorage.clear();
    window.location.href = 'index.html';
}

// Jump to specific time
function jumpToTime() {
    const hours = parseInt(document.getElementById('jumpHours').value) || 0;
    const minutes = parseInt(document.getElementById('jumpMinutes').value) || 0;
    const seconds = parseInt(document.getElementById('jumpSeconds').value) || 0;

    const totalSeconds = hours * 3600 + minutes * 60 + seconds;
    const videoPlayer = document.getElementById('videoPlayer');

    if (totalSeconds <= videoPlayer.duration) {
        videoPlayer.currentTime = totalSeconds;
        saveWatchPosition(totalSeconds);
    } else {
        alert('입력한 시간이 영상 길이를 초과합니다.');
    }
}

// Skip forward or backward
function skipTime(seconds) {
    const videoPlayer = document.getElementById('videoPlayer');
    const newTime = videoPlayer.currentTime + seconds;

    if (newTime >= 0 && newTime <= videoPlayer.duration) {
        videoPlayer.currentTime = newTime;
        saveWatchPosition(Math.floor(newTime));
    }
}

// Load recommendations based on watch history
async function loadRecommendations() {
    try {
        const userId = localStorage.getItem('userId');
        const response = await fetch(`${API_BASE}/recommendations/${userId}`, {
            headers: {
                'Authorization': localStorage.getItem('sessionId')
            }
        });

        if (response.ok) {
            const data = await response.json();
            if (data.success && data.recommendations.length > 0) {
                displayRecommendations(data.recommendations);
            }
        }
    } catch (error) {
        console.error('Error loading recommendations:', error);
    }
}

// Display recommendations
function displayRecommendations(videos) {
    const recommendationsDiv = document.getElementById('recommendations');
    const listDiv = document.getElementById('recommendationList');

    listDiv.innerHTML = '';

    videos.forEach(video => {
        const card = document.createElement('div');
        card.className = 'recommendation-card';
        card.innerHTML = `
            <img src="http://localhost:8080/${video.thumbnail_path}"
                 alt="${video.title}"
                 onerror="this.src='data:image/svg+xml,<svg xmlns=%22http://www.w3.org/2000/svg%22 width=%22200%22 height=%22150%22><rect width=%22200%22 height=%22150%22 fill=%22%23333%22/><text x=%2250%%22 y=%2250%%22 fill=%22white%22 text-anchor=%22middle%22>No Image</text></svg>'">
            <div class="recommendation-info">
                <h4>${video.title}</h4>
                <p>${video.description || ''}</p>
                <a href="player.html?id=${video.id}" class="btn-primary">시청하기</a>
            </div>
        `;
        listDiv.appendChild(card);
    });

    recommendationsDiv.style.display = 'block';
}

// Load all episodes (videos list) for "전체회차" section
async function loadAllEpisodes() {
    try {
        const response = await fetch(`${API_BASE}/videos`);
        const data = await response.json();

        if (response.ok && data.success && data.videos.length > 0) {
            displayEpisodes(data.videos);
        }
    } catch (error) {
        console.error('Error loading episodes:', error);
    }
}

// Display episodes in grid
function displayEpisodes(videos) {
    const episodeList = document.getElementById('episodeList');
    episodeList.innerHTML = '';

    videos.forEach((video, index) => {
        const card = document.createElement('div');
        card.className = 'episode-card';

        // Mark current video
        if (video.id == videoId) {
            card.classList.add('current');
        }

        card.innerHTML = `
            <h4>${video.title}</h4>
            <p style="font-size: 0.85rem; color: #999; margin: 5px 0;">
                ${formatDuration(video.duration)}
            </p>
            <p style="font-size: 0.85rem; color: #bbb;">
                ${video.description ? video.description.substring(0, 50) + '...' : ''}
            </p>
        `;

        card.addEventListener('click', () => {
            window.location.href = `player.html?id=${video.id}`;
        });

        episodeList.appendChild(card);
    });
}

// Action button handlers
function toggleLike() {
    const likeCount = document.getElementById('likeCount');
    const currentCount = parseInt(likeCount.textContent);
    likeCount.textContent = currentCount + 1;
    alert('좋아요를 눌렀습니다!');
}

function shareVideo() {
    const url = window.location.href;
    navigator.clipboard.writeText(url).then(() => {
        alert('링크가 클립보드에 복사되었습니다!');
    }).catch(() => {
        alert('링크 복사 실패');
    });
}

function reportVideo() {
    alert('신고 기능은 준비 중입니다.');
}

function toggleBookmark() {
    alert('스크랩되었습니다!');
}

// Keyboard controls for video playback
document.addEventListener('keydown', (event) => {
    const videoPlayer = document.getElementById('videoPlayer');

    // Prevent default behavior if video player exists
    if (!videoPlayer) return;

    switch(event.key) {
        case 'ArrowLeft':
            // 뒤로 10초
            event.preventDefault();
            skipTime(-10);
            showSkipIndicator('⏪ 10초 뒤로');
            break;

        case 'ArrowRight':
            // 앞으로 10초
            event.preventDefault();
            skipTime(10);
            showSkipIndicator('⏩ 10초 앞으로');
            break;

        case ' ':
        case 'k':
            // 스페이스바 또는 k: 재생/일시정지
            event.preventDefault();
            if (videoPlayer.paused) {
                videoPlayer.play();
                showSkipIndicator('▶ 재생');
            } else {
                videoPlayer.pause();
                showSkipIndicator('⏸ 일시정지');
            }
            break;

        case 'f':
            // f: 전체화면 토글
            event.preventDefault();
            if (document.fullscreenElement) {
                document.exitFullscreen();
            } else {
                videoPlayer.requestFullscreen();
            }
            break;

        case 'm':
            // m: 음소거 토글
            event.preventDefault();
            videoPlayer.muted = !videoPlayer.muted;
            showSkipIndicator(videoPlayer.muted ? '🔇 음소거' : '🔊 음소거 해제');
            break;
    }
});

// Show skip indicator overlay
function showSkipIndicator(text) {
    // Remove existing indicator if any
    const existing = document.querySelector('.skip-indicator');
    if (existing) {
        existing.remove();
    }

    // Create new indicator
    const indicator = document.createElement('div');
    indicator.className = 'skip-indicator';
    indicator.textContent = text;
    indicator.style.cssText = `
        position: fixed;
        top: 50%;
        left: 50%;
        transform: translate(-50%, -50%);
        background: rgba(0, 0, 0, 0.8);
        color: white;
        padding: 20px 40px;
        border-radius: 10px;
        font-size: 1.5rem;
        z-index: 9999;
        pointer-events: none;
        animation: fadeInOut 0.8s ease-in-out;
    `;

    document.body.appendChild(indicator);

    // Remove after animation
    setTimeout(() => {
        indicator.remove();
    }, 800);
}

// Add CSS animation for skip indicator
const style = document.createElement('style');
style.textContent = `
    @keyframes fadeInOut {
        0% { opacity: 0; transform: translate(-50%, -50%) scale(0.8); }
        30% { opacity: 1; transform: translate(-50%, -50%) scale(1); }
        70% { opacity: 1; transform: translate(-50%, -50%) scale(1); }
        100% { opacity: 0; transform: translate(-50%, -50%) scale(0.8); }
    }
`;
document.head.appendChild(style);
