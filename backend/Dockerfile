# OTT Streaming Server - Backend Dockerfile
# Multi-stage build for C11 backend with QUIC support

# Stage 1: Builder
FROM debian:bookworm-slim AS builder

# Install build dependencies
RUN apt-get update && apt-get install -y \
    build-essential \
    cmake \
    libssl-dev \
    libsqlite3-dev \
    libcjson-dev \
    libngtcp2-dev \
    libngtcp2-crypto-ossl-dev \
    libnghttp3-dev \
    && rm -rf /var/lib/apt/lists/*

WORKDIR /build

# Copy source code
COPY . .

# Build with QUIC enabled
RUN mkdir -p build/release-unix && \
    cd build/release-unix && \
    cmake -DCMAKE_BUILD_TYPE=Release -DENABLE_QUIC=ON ../.. && \
    make -j$(nproc)

# Stage 2: Runtime
FROM debian:bookworm-slim

# Install runtime dependencies
RUN apt-get update && apt-get install -y \
    libssl3 \
    libsqlite3-0 \
    libcjson1 \
    libngtcp2-16 \
    libngtcp2-crypto-ossl2 \
    libnghttp3-9 \
    ffmpeg \
    curl \
    && rm -rf /var/lib/apt/lists/* \
    && useradd -r -s /bin/false ott

# Create directories
RUN mkdir -p /app /data /public/videos /public/thumbnails /logs /certs \
    && chown -R ott:ott /app /data /public /logs

WORKDIR /app

# Copy built binary
COPY --from=builder /build/build/release-unix/ott_server /app/
RUN chmod +x /app/ott_server

# Switch to non-root user
USER ott

# Expose ports (TCP for API, UDP for QUIC)
EXPOSE 3001/tcp 3002/udp

# Health check
HEALTHCHECK --interval=30s --timeout=10s --start-period=5s --retries=3 \
    CMD curl -sf http://localhost:3001/api/videos?limit=1 || exit 1

# Start server
CMD ["/app/ott_server"]
