/**
 * QUIC 연결 워밍업 서비스
 * - Alt-Svc 헤더 캐싱 (HTTP/1.1 API 호출)
 * - Keepalive로 QUIC 연결 유지 (3분 주기)
 */
import CONFIG from '../config';

// Keepalive 상태 관리
let keepaliveInterval = null;
const KEEPALIVE_INTERVAL_MS = 3 * 60 * 1000; // 3분

/**
 * Alt-Svc 워밍업 (HTTP/1.1 API 호출로 Alt-Svc 헤더 캐싱)
 * @returns {Promise<boolean>} 성공 여부
 */
export const warmupAltSvc = async () => {
  if (!CONFIG.QUIC_URL) {
    return false;
  }

  try {
    const controller = new AbortController();
    const timeoutId = setTimeout(() => controller.abort(), 5000); // 5초 타임아웃

    const response = await fetch(`${CONFIG.API_BASE_URL}/api/videos`, {
      method: 'GET',
      credentials: 'include',
      signal: controller.signal,
    });

    clearTimeout(timeoutId);

    // Alt-Svc 헤더 확인 (디버깅용)
    const altSvc = response.headers.get('Alt-Svc');
    if (altSvc) {
      console.debug('[QUIC] Alt-Svc 캐시됨:', altSvc);
      return true;
    }
  } catch (error) {
    // 조용히 실패 처리 - TCP 폴백 가능
    console.debug('[QUIC] Alt-Svc 워밍업 실패 (무시됨)');
  }
  return false;
};

/**
 * QUIC Keepalive 시작 (3분 주기로 Alt-Svc 갱신)
 * 로그인 성공 시 또는 이미 로그인된 상태로 앱 로드 시 호출
 */
export const startQuicKeepalive = () => {
  if (!CONFIG.QUIC_URL) {
    return;
  }

  // 이미 실행 중이면 중복 방지
  if (keepaliveInterval) {
    return;
  }

  console.debug('[QUIC] Keepalive 시작 (3분 주기)');

  keepaliveInterval = setInterval(async () => {
    try {
      const controller = new AbortController();
      const timeoutId = setTimeout(() => controller.abort(), 5000); // 5초 타임아웃

      const response = await fetch(`${CONFIG.API_BASE_URL}/api/videos`, {
        method: 'GET',
        credentials: 'include',
        signal: controller.signal,
      });

      clearTimeout(timeoutId);

      if (response.ok) {
        console.debug('[QUIC] Keepalive 성공');
      }
    } catch {
      // 조용히 실패 처리
      console.debug('[QUIC] Keepalive 실패 (무시됨)');
    }
  }, KEEPALIVE_INTERVAL_MS);
};

/**
 * QUIC Keepalive 중지
 * 로그아웃 시 또는 앱 언마운트 시 호출
 */
export const stopQuicKeepalive = () => {
  if (keepaliveInterval) {
    console.debug('[QUIC] Keepalive 중지');
    clearInterval(keepaliveInterval);
    keepaliveInterval = null;
  }
};

/**
 * Keepalive 상태 조회
 * @returns {boolean} Keepalive 실행 중 여부
 */
export const isKeepaliveRunning = () => {
  return keepaliveInterval !== null;
};
