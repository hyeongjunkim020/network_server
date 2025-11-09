# OTT Streaming Server Dockerfile
FROM debian:bullseye-slim

# Install dependencies
RUN apt-get update && apt-get install -y \
    gcc \
    g++ \
    make \
    libmysqlclient-dev \
    mysql-client \
    curl \
    && rm -rf /var/lib/apt/lists/*

# Set working directory
WORKDIR /app

# Copy source files
COPY server/ ./server/
COPY client/ ./client/
COPY public/ ./public/
COPY database/ ./database/
COPY Makefile ./

# Build the server
RUN make clean && make

# Expose port
EXPOSE 8080

# Run the server
CMD ["./bin/ott_server"]
