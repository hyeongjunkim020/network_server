# OTT Streaming Server - Frontend Dockerfile
# Multi-stage build for React 18 + Vite with Nginx

# Stage 1: Builder
FROM node:20-alpine AS builder

WORKDIR /app

# Copy package files (context is project root)
COPY frontend/package*.json ./

# Install dependencies
RUN npm ci

# Copy source code
COPY frontend/ .

# Build arguments for API URLs (반드시 docker-compose에서 주입)
ARG VITE_API_URL
ARG VITE_QUIC_URL

# Set environment variables for build
ENV VITE_API_URL=$VITE_API_URL
ENV VITE_QUIC_URL=$VITE_QUIC_URL

# Build production
RUN npm run build

# Stage 2: Nginx
FROM nginx:alpine

# Copy nginx configuration (context is project root)
COPY docker/nginx.conf /etc/nginx/nginx.conf

# Copy built files
COPY --from=builder /app/dist /usr/share/nginx/html


# Expose port
EXPOSE 3000

# Start nginx
CMD ["nginx", "-g", "daemon off;"]
