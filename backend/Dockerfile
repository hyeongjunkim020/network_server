# OTT Streaming Server - Backend Dockerfile
# Multi-stage build with QuicTLS for QUIC/HTTP3 support

# ============================================
# Stage 1: Builder (QuicTLS + ngtcp2 + nghttp3)
# ============================================
FROM debian:bookworm-slim AS builder

# 빌드 도구 설치
RUN apt-get update && apt-get install -y \
    build-essential \
    cmake \
    git \
    autoconf \
    automake \
    libtool \
    pkg-config \
    libsqlite3-dev \
    libcjson-dev \
    && rm -rf /var/lib/apt/lists/*

WORKDIR /deps

# QuicTLS 빌드 (OpenSSL 3.1.x + QUIC 패치)
# --libdir=lib 으로 lib64 대신 lib 디렉토리에 설치 (curl.se/docs/http3.html 참고)
RUN git clone --depth 1 -b openssl-3.1.7+quic https://github.com/quictls/openssl && \
    cd openssl && \
    ./config enable-tls1_3 --prefix=/opt/quictls --openssldir=/opt/quictls/ssl --libdir=lib && \
    make -j$(nproc) && \
    make install_sw

# nghttp3 먼저 빌드 (curl.se/docs/http3.html 권장 순서)
RUN git clone --depth 1 https://github.com/ngtcp2/nghttp3 && \
    cd nghttp3 && \
    git submodule update --init --depth 1 && \
    autoreconf -fi && \
    ./configure --prefix=/opt/nghttp3 --enable-lib-only && \
    make -j$(nproc) && \
    make install

# ngtcp2 빌드 (QuicTLS 백엔드) - 서브모듈 포함!
# curl.se/docs/http3.html 참고: PKG_CONFIG_PATH에 QuicTLS와 nghttp3 모두 포함
RUN git clone --depth 1 https://github.com/ngtcp2/ngtcp2 && \
    cd ngtcp2 && \
    git submodule update --init --depth 1 && \
    autoreconf -fi && \
    echo "=== ngtcp2 configure START ===" && \
    ./configure PKG_CONFIG_PATH=/opt/quictls/lib/pkgconfig:/opt/nghttp3/lib/pkgconfig \
                LDFLAGS="-Wl,-rpath,/opt/quictls/lib" \
                --prefix=/opt/ngtcp2 \
                --enable-lib-only 2>&1 | tee /tmp/ngtcp2_configure.log && \
    echo "=== ngtcp2 configure QUIC detection ===" && \
    grep -i "quic\|SSL_provide\|quictls\|openssl" /tmp/ngtcp2_configure.log || true && \
    echo "=== ngtcp2 configure END ===" && \
    make -j$(nproc) && \
    make install && \
    echo "=== ngtcp2 installed libraries ===" && \
    ls -la /opt/ngtcp2/lib/ && \
    echo "=== ngtcp2 installed headers ===" && \
    ls -la /opt/ngtcp2/include/ngtcp2/ && \
    echo "=== ngtcp2_crypto_quictls.h FULL content ===" && \
    cat /opt/ngtcp2/include/ngtcp2/ngtcp2_crypto_quictls.h

WORKDIR /build

# 소스 코드 복사 (docker-compose context가 프로젝트 루트)
COPY backend/ ./backend/

# 애플리케이션 빌드
ENV PKG_CONFIG_PATH=/opt/quictls/lib/pkgconfig:/opt/ngtcp2/lib/pkgconfig:/opt/nghttp3/lib/pkgconfig
ENV LD_LIBRARY_PATH=/opt/quictls/lib:/opt/ngtcp2/lib:/opt/nghttp3/lib

# 라이브러리 설치 확인
RUN echo "=== Verify library installations ===" && \
    ls -la /opt/quictls/lib/ | head -20 && \
    ls -la /opt/ngtcp2/lib/ && \
    ls -la /opt/nghttp3/lib/

RUN mkdir -p backend/build/release-unix && \
    cd backend/build/release-unix && \
    cmake -DCMAKE_BUILD_TYPE=Release \
          -DENABLE_QUIC=ON \
          -DQUICTLS_ROOT=/opt/quictls \
          -DNGTCP2_ROOT=/opt/ngtcp2 \
          -DNGHTTP3_ROOT=/opt/nghttp3 \
          ../.. && \
    make -j$(nproc)

# ============================================
# Stage 2: Runtime
# ============================================
FROM debian:bookworm-slim

# 런타임 의존성 (QUIC 라이브러리 제외 - 직접 복사)
RUN apt-get update && apt-get install -y \
    libsqlite3-0 \
    libcjson1 \
    ffmpeg \
    curl \
    && rm -rf /var/lib/apt/lists/*

# 디렉토리 생성 (root로 실행 - 볼륨 마운트 권한 문제 방지)
RUN mkdir -p /app /data /public/videos /public/thumbnails /logs /certs /opt/lib

# QuicTLS/ngtcp2/nghttp3 공유 라이브러리 복사
COPY --from=builder /opt/quictls/lib/libssl.so* /opt/lib/
COPY --from=builder /opt/quictls/lib/libcrypto.so* /opt/lib/
COPY --from=builder /opt/ngtcp2/lib/libngtcp2*.so* /opt/lib/
COPY --from=builder /opt/nghttp3/lib/libnghttp3*.so* /opt/lib/

# 라이브러리 경로 설정
RUN echo "/opt/lib" > /etc/ld.so.conf.d/quic.conf && ldconfig

WORKDIR /app

# 빌드된 바이너리 복사
COPY --from=builder /build/backend/build/release-unix/ott_server /app/
RUN chmod +x /app/ott_server

EXPOSE 3001/tcp 3002/udp

HEALTHCHECK --interval=30s --timeout=10s --start-period=5s --retries=3 \
    CMD curl -sf http://localhost:3001/api/videos?limit=1 || exit 1

CMD ["/app/ott_server"]
