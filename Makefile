# OTT Streaming Server Makefile
# Windows (MinGW/MSVC) 환경

# 컴파일러 설정
CC = gcc
CFLAGS = -Wall -Wextra -O2 -std=c11
LDFLAGS = -lws2_32

# Load environment configuration
ifneq (,$(wildcard env.conf.mk))
    include env.conf.mk
else
    $(error Please run setup_env.bat first to detect your environment!)
endif

# MySQL 설정 (env.conf에서 로드된 값을 컴파일러 플래그로 변환)
MYSQL_INCLUDE_FLAG = -I"$(MYSQL_INCLUDE)"
MYSQL_LIB_FLAG = -L"$(MYSQL_LIB)" -lmysql

# 디렉토리
SRC_DIR = server
BUILD_DIR = build
BIN_DIR = bin

# 소스 파일
SOURCES = $(SRC_DIR)/main.c \
          $(SRC_DIR)/server.c \
          $(SRC_DIR)/config.c \
          $(SRC_DIR)/database.c \
          $(SRC_DIR)/api.c \
          $(SRC_DIR)/thumbnail.c

# 오브젝트 파일
OBJECTS = $(BUILD_DIR)/main.o \
          $(BUILD_DIR)/server.o \
          $(BUILD_DIR)/config.o \
          $(BUILD_DIR)/database.o \
          $(BUILD_DIR)/api.o \
          $(BUILD_DIR)/thumbnail.o

# 실행 파일
TARGET = $(BIN_DIR)/ott_server.exe

# 기본 타겟
all: directories $(TARGET)

# 디렉토리 생성
directories:
	@cmd /c "if not exist $(BUILD_DIR) mkdir $(BUILD_DIR)"
	@cmd /c "if not exist $(BIN_DIR) mkdir $(BIN_DIR)"

# 실행 파일 빌드
$(TARGET): $(OBJECTS)
	$(CC) $(OBJECTS) -o $(TARGET) $(LDFLAGS) $(MYSQL_LIB_FLAG)
	@echo Build complete: $(TARGET)

# 오브젝트 파일 컴파일
$(BUILD_DIR)/main.o: $(SRC_DIR)/main.c
	$(CC) $(CFLAGS) $(MYSQL_INCLUDE_FLAG) -c $(SRC_DIR)/main.c -o $(BUILD_DIR)/main.o

$(BUILD_DIR)/server.o: $(SRC_DIR)/server.c
	$(CC) $(CFLAGS) $(MYSQL_INCLUDE_FLAG) -c $(SRC_DIR)/server.c -o $(BUILD_DIR)/server.o

$(BUILD_DIR)/config.o: $(SRC_DIR)/config.c
	$(CC) $(CFLAGS) -c $(SRC_DIR)/config.c -o $(BUILD_DIR)/config.o

$(BUILD_DIR)/database.o: $(SRC_DIR)/database.c
	$(CC) $(CFLAGS) $(MYSQL_INCLUDE_FLAG) -c $(SRC_DIR)/database.c -o $(BUILD_DIR)/database.o

$(BUILD_DIR)/api.o: $(SRC_DIR)/api.c
	$(CC) $(CFLAGS) $(MYSQL_INCLUDE_FLAG) -c $(SRC_DIR)/api.c -o $(BUILD_DIR)/api.o

$(BUILD_DIR)/thumbnail.o: $(SRC_DIR)/thumbnail.c
	$(CC) $(CFLAGS) -c $(SRC_DIR)/thumbnail.c -o $(BUILD_DIR)/thumbnail.o

# 실행
run: $(TARGET)
	@echo ======================================
	@echo Starting MySQL Server...
	@echo ======================================
	@powershell -Command "Start-Process -FilePath '$(MYSQL_BIN)/mysqld.exe' -ArgumentList '--datadir=$(MYSQL_DATA)','--console' -WindowStyle Normal"
	@echo Waiting for MySQL to be ready...
	@powershell -Command "Start-Sleep -Seconds 3"
	@echo ======================================
	@echo Starting OTT Server...
	@echo ======================================
	@echo Server will be available at http://localhost:8080
	@echo Press Ctrl+C to stop the server
	@cmd /c "set PATH=$(GCC_BIN);$(MYSQL_BIN);%PATH% && cd $(BIN_DIR) && ott_server.exe"

# 정리
clean:
	@cmd /c "if exist $(BUILD_DIR) rmdir /s /q $(BUILD_DIR)"
	@cmd /c "if exist $(BIN_DIR) rmdir /s /q $(BIN_DIR)"
	@echo Clean complete

# 재빌드
rebuild: clean all

# 도움말
help:
	@echo OTT Streaming Server Build System
	@echo.
	@echo Targets:
	@echo   all      - Build the server (default)
	@echo   run      - Build and run the server
	@echo   clean    - Remove build files
	@echo   rebuild  - Clean and rebuild
	@echo   help     - Show this help message
	@echo.
	@echo Note: Update MYSQL_INCLUDE and MYSQL_LIB paths for your MySQL installation

.PHONY: all directories run clean rebuild help
