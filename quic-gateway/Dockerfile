# QUIC Gateway - Nginx TCP+UDP Proxy
# TCP: Alt-Svc 헤더 광고 (HTTPS)
# UDP: QUIC 패스스루 → 백엔드

FROM nginx:alpine

# stream 모듈은 nginx:alpine에 기본 포함
COPY nginx.conf /etc/nginx/nginx.conf

# TCP + UDP 모두 노출
EXPOSE 4001

CMD ["nginx", "-g", "daemon off;"]
