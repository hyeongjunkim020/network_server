/**
 * QUIC 연결 워밍업 서비스
 * - Alt-Svc 헤더 캐싱 (HTTP/1.1 API 호출)
 * - QUIC /health 핑 (연결 확립 + 0-RTT 데이터 캐싱)
 */
import CONFIG from '../config';

// 워밍업 상태 관리
let warmupAttempted = false;
let warmupSuccessful = false;
let warmupListeners = [];

/**
 * 워밍업 상태 구독
 * @param {Function} callback - 워밍업 완료 시 호출될 콜백
 * @returns {Function} 구독 해제 함수
 */
export const subscribeWarmup = (callback) => {
  warmupListeners.push(callback);
  // 이미 완료된 경우 즉시 호출
  if (warmupAttempted) {
    callback(warmupSuccessful);
  }
  return () => {
    warmupListeners = warmupListeners.filter((cb) => cb !== callback);
  };
};

/**
 * 워밍업 결과 브로드캐스트
 */
const notifyListeners = (success) => {
  warmupListeners.forEach((cb) => cb(success));
};

/**
 * Alt-Svc 워밍업 (HTTP/1.1 API 호출로 Alt-Svc 헤더 캐싱)
 * @returns {Promise<boolean>} 성공 여부
 */
export const warmupAltSvc = async () => {
  if (!CONFIG.QUIC_URL) {
    return false;
  }

  try {
    // GET 요청으로 Alt-Svc 헤더 캐싱 (HEAD는 백엔드 미지원)
    const response = await fetch(`${CONFIG.API_BASE_URL}/api/videos`, {
      method: 'GET',
      credentials: 'include',
    });

    // Alt-Svc 헤더 확인 (디버깅용)
    const altSvc = response.headers.get('Alt-Svc');
    if (altSvc) {
      console.log('[Alt-Svc] 캐시됨:', altSvc);
      return true;
    }
  } catch (error) {
    console.warn('[Alt-Svc Warmup] 실패:', error.message);
  }
  return false;
};

/**
 * QUIC 서버 /health 핑
 * - fetch API 사용 (브라우저가 Alt-Svc 캐시 기반으로 QUIC 시도)
 * - 타임아웃 3초
 * @returns {Promise<boolean>} QUIC 연결 성공 여부
 */
export const warmupQuicConnection = async () => {
  if (!CONFIG.QUIC_URL || warmupAttempted) {
    return warmupSuccessful;
  }

  warmupAttempted = true;

  try {
    const controller = new AbortController();
    const timeoutId = setTimeout(() => controller.abort(), 3000);

    const response = await fetch(`${CONFIG.QUIC_URL}/health`, {
      method: 'GET',
      signal: controller.signal,
      // credentials 생략 - health는 인증 불필요
    });

    clearTimeout(timeoutId);

    if (response.ok) {
      const data = await response.json();
      warmupSuccessful = data.protocol === 'h3';
      console.log('[QUIC Warmup] 성공:', data);
    }
  } catch (error) {
    if (error.name === 'AbortError') {
      console.warn('[QUIC Warmup] 타임아웃 (3초 초과)');
    } else {
      console.warn('[QUIC Warmup] 실패 (TCP 폴백 가능):', error.message);
    }
    warmupSuccessful = false;
  }

  notifyListeners(warmupSuccessful);
  return warmupSuccessful;
};

/**
 * 워밍업 상태 조회
 * @returns {Object} 워밍업 상태 정보
 */
export const getWarmupStatus = () => ({
  attempted: warmupAttempted,
  successful: warmupSuccessful,
  quicAvailable: !!CONFIG.QUIC_URL,
});

/**
 * 워밍업 상태 초기화 (테스트용)
 */
export const resetWarmupState = () => {
  warmupAttempted = false;
  warmupSuccessful = false;
  warmupListeners = [];
};
