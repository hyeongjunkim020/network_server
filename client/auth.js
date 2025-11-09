// Authentication JavaScript

const API_BASE = 'http://localhost:8080/api';

document.getElementById('loginForm').addEventListener('submit', async (e) => {
    e.preventDefault();

    const username = document.getElementById('username').value;
    const password = document.getElementById('password').value;
    const errorMessage = document.getElementById('errorMessage');

    try {
        const response = await fetch(`${API_BASE}/login`, {
            method: 'POST',
            headers: {
                'Content-Type': 'application/json',
            },
            body: JSON.stringify({ username, password })
        });

        const data = await response.json();

        if (response.ok && data.success) {
            // Save user info to localStorage
            localStorage.setItem('userId', data.userId);
            localStorage.setItem('username', username);
            localStorage.setItem('sessionId', data.sessionId);
            localStorage.setItem('isAdmin', data.isAdmin ? 'true' : 'false');

            // Redirect to videos page
            window.location.href = 'videos.html';
        } else {
            showError(data.message || 'Login failed. Please check your credentials.');
        }
    } catch (error) {
        console.error('Login error:', error);
        showError('Unable to connect to server. Please try again later.');
    }
});

function showError(message) {
    const errorMessage = document.getElementById('errorMessage');
    errorMessage.textContent = message;
    errorMessage.classList.add('show');

    setTimeout(() => {
        errorMessage.classList.remove('show');
    }, 5000);
}

// Check if already logged in
if (localStorage.getItem('userId')) {
    window.location.href = 'videos.html';
}
