# Docker로 OTT 서버 실행하기

이 가이드는 Docker를 사용하여 OTT 스트리밍 서버를 실행하는 방법을 설명합니다.

## 사전 요구사항

- Docker Desktop 설치 (Windows/Mac/Linux)
- Docker Compose 설치 (Docker Desktop에 포함됨)

## Docker Compose로 실행하기

### 1. 서버 시작

```bash
docker-compose up -d
```

이 명령은 다음을 수행합니다:
- MySQL 8.4 컨테이너 시작
- 데이터베이스 자동 초기화 (schema.sql, insert_videos.sql 실행)
- OTT 서버 빌드 및 시작

### 2. 서버 상태 확인

```bash
docker-compose ps
```

### 3. 로그 확인

```bash
# 모든 서비스 로그
docker-compose logs -f

# OTT 서버 로그만
docker-compose logs -f ott_server

# MySQL 로그만
docker-compose logs -f mysql
```

### 4. 서버 접속

브라우저에서 다음 주소로 접속:
```
http://localhost:8080
```

### 5. 서버 중지

```bash
docker-compose down
```

### 6. 서버 중지 및 데이터 삭제

```bash
docker-compose down -v
```

## Dockerfile만 사용하기

### OTT 서버 이미지 빌드

```bash
docker build -t ott-server .
```

### 컨테이너 실행 (MySQL이 이미 실행 중인 경우)

```bash
docker run -d \
  --name ott_server \
  -p 8080:8080 \
  -e MYSQL_HOST=host.docker.internal \
  -e MYSQL_USER=root \
  -e MYSQL_PASSWORD="" \
  -e MYSQL_DATABASE=ott_streaming \
  -v $(pwd)/public:/app/public \
  ott-server
```

## 환경 변수

OTT 서버는 다음 환경 변수를 지원합니다:

- `MYSQL_HOST`: MySQL 서버 호스트 (기본값: localhost)
- `MYSQL_PORT`: MySQL 서버 포트 (기본값: 3306)
- `MYSQL_USER`: MySQL 사용자 (기본값: root)
- `MYSQL_PASSWORD`: MySQL 비밀번호 (기본값: 빈 문자열)
- `MYSQL_DATABASE`: 데이터베이스 이름 (기본값: ott_streaming)

## 트러블슈팅

### MySQL 연결 실패

```bash
# MySQL 컨테이너가 준비되었는지 확인
docker-compose logs mysql

# MySQL 컨테이너에 직접 접속하여 확인
docker exec -it ott_mysql mysql -u root ott_streaming
```

### 비디오 파일이 보이지 않음

```bash
# public 디렉토리가 올바르게 마운트되었는지 확인
docker exec -it ott_server ls -la /app/public/videos
docker exec -it ott_server ls -la /app/public/thumbnails
```

### 서버 재빌드

```bash
# 캐시 없이 다시 빌드
docker-compose build --no-cache

# 서비스 재시작
docker-compose up -d --force-recreate
```

## 개발 모드

개발 중에는 소스 코드 변경 시마다 서버를 재빌드해야 합니다:

```bash
# 서버 중지
docker-compose down

# 서버 재빌드 및 시작
docker-compose up -d --build
```

## 프로덕션 배포

프로덕션 환경에서는 다음을 고려하세요:

1. MySQL 비밀번호 설정
2. 환경 변수를 `.env` 파일로 관리
3. 볼륨 백업 설정
4. 로그 로테이션 설정
5. 리버스 프록시 (Nginx) 사용

### .env 파일 예시

```env
MYSQL_ROOT_PASSWORD=your_secure_password
MYSQL_DATABASE=ott_streaming
```

## 포트 정보

- 8080: OTT 웹 서버
- 3306: MySQL 데이터베이스

## 볼륨 정보

- `mysql_data`: MySQL 데이터 저장
- `./public`: 비디오 및 썸네일 파일 (호스트와 공유)
