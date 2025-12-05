cmake_minimum_required(VERSION 3.10)
project(OTT_Streaming_Server VERSION 2.0.0)

# Set C standard
set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

# Set project description
set(PROJECT_DESCRIPTION "Secure OTT Video Streaming Server with Cross-Platform Support")

# Add compiler flags
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

# Compiler flags for different platforms and build types
if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
    set(CMAKE_C_FLAGS "${CMAKE_C_FLAGS} -Wall -Wextra -D_FORTIFY_SOURCE=2 -fstack-protector-strong")
    set(CMAKE_C_FLAGS_DEBUG "-g -O0 -DDEBUG")
    set(CMAKE_C_FLAGS_RELEASE "-O2 -DNDEBUG")
elseif(MSVC)
    set(CMAKE_C_FLAGS "${CMAKE_C_FLAGS} /W4 /utf-8")
    set(CMAKE_C_FLAGS_DEBUG "/Zi /Od /DDEBUG")
    set(CMAKE_C_FLAGS_RELEASE "/O2 /DNDEBUG")
endif()

# Platform detection
if(WIN32)
    add_definitions(-DWIN32)
    set(PLATFORM_NAME "Windows")
elseif(APPLE)
    add_definitions(-DMACOS)
    set(PLATFORM_NAME "macOS")
elseif(UNIX)
    add_definitions(-DLINUX)
    set(PLATFORM_NAME "Linux")
endif()

message(STATUS "Building for: ${PLATFORM_NAME}")
message(STATUS "Build type: ${CMAKE_BUILD_TYPE}")

# Find required packages
find_package(Threads REQUIRED)
find_package(SQLite3 REQUIRED)

# OpenSSL / QuicTLS
# Note: QUICTLS_ROOT must be checked BEFORE find_package(OpenSSL) for Docker QUIC builds
if(DEFINED QUICTLS_ROOT)
    # Docker QUIC build: Use QuicTLS instead of system OpenSSL
    message(STATUS "Using QuicTLS from: ${QUICTLS_ROOT}")
    set(OPENSSL_ROOT_DIR ${QUICTLS_ROOT})
    set(OPENSSL_INCLUDE_DIR ${QUICTLS_ROOT}/include)
    # Check for lib64 (common on Linux) or lib
    if(EXISTS "${QUICTLS_ROOT}/lib64")
        set(OPENSSL_LIBRARIES
            ${QUICTLS_ROOT}/lib64/libssl.so
            ${QUICTLS_ROOT}/lib64/libcrypto.so)
    else()
        set(OPENSSL_LIBRARIES
            ${QUICTLS_ROOT}/lib/libssl.so
            ${QUICTLS_ROOT}/lib/libcrypto.so)
    endif()
elseif(APPLE)
    # macOS with Homebrew
    set(OPENSSL_ROOT_DIR /opt/homebrew/opt/openssl@3)
    set(OPENSSL_INCLUDE_DIR ${OPENSSL_ROOT_DIR}/include)
    set(OPENSSL_LIBRARIES ${OPENSSL_ROOT_DIR}/lib/libssl.dylib ${OPENSSL_ROOT_DIR}/lib/libcrypto.dylib)
else()
    # Linux/Windows: System OpenSSL
    find_package(OpenSSL REQUIRED)
endif()

# cJSON
if(APPLE)
    # macOS with Homebrew
    set(CJSON_INCLUDE_DIR /opt/homebrew/opt/cjson/include)
    set(CJSON_LIBRARIES /opt/homebrew/opt/cjson/lib/libcjson.dylib)
elseif(WIN32)
    # Windows - assume vcpkg or manual installation
    find_path(CJSON_INCLUDE_DIR cjson/cJSON.h)
    find_library(CJSON_LIBRARIES cjson)
else()
    # Linux
    find_path(CJSON_INCLUDE_DIR cjson/cJSON.h)
    find_library(CJSON_LIBRARIES cjson)
endif()

# QUIC/HTTP3 Support (Optional)
option(ENABLE_QUIC "Enable QUIC/HTTP3 support" OFF)

if(ENABLE_QUIC)
    message(STATUS "QUIC/HTTP3 support: ENABLED")
    add_definitions(-DENABLE_QUIC)

    # ngtcp2/nghttp3 custom paths (Docker build)
    # Note: QUICTLS_ROOT is handled in the OpenSSL section above
    if(DEFINED NGTCP2_ROOT)
        message(STATUS "Using ngtcp2 from: ${NGTCP2_ROOT}")
        set(NGTCP2_INCLUDE_DIR ${NGTCP2_ROOT}/include)
        # Search both lib and lib64 directories
        find_library(NGTCP2_LIBRARY ngtcp2
                     PATHS ${NGTCP2_ROOT}/lib ${NGTCP2_ROOT}/lib64
                     NO_DEFAULT_PATH)
        find_library(NGTCP2_CRYPTO_QUICTLS_LIBRARY ngtcp2_crypto_quictls
                     PATHS ${NGTCP2_ROOT}/lib ${NGTCP2_ROOT}/lib64
                     NO_DEFAULT_PATH)
        set(NGTCP2_CRYPTO_OPENSSL_LIBRARY ${NGTCP2_CRYPTO_QUICTLS_LIBRARY})
        message(STATUS "  NGTCP2_LIBRARY: ${NGTCP2_LIBRARY}")
        message(STATUS "  NGTCP2_CRYPTO: ${NGTCP2_CRYPTO_QUICTLS_LIBRARY}")
    endif()

    if(DEFINED NGHTTP3_ROOT)
        message(STATUS "Using nghttp3 from: ${NGHTTP3_ROOT}")
        set(NGHTTP3_INCLUDE_DIR ${NGHTTP3_ROOT}/include)
        # Search both lib and lib64 directories
        find_library(NGHTTP3_LIBRARY nghttp3
                     PATHS ${NGHTTP3_ROOT}/lib ${NGHTTP3_ROOT}/lib64
                     NO_DEFAULT_PATH)
        message(STATUS "  NGHTTP3_LIBRARY: ${NGHTTP3_LIBRARY}")
    endif()

    # Fallback: System paths for non-Docker builds
    if(NOT DEFINED NGTCP2_ROOT)
        # ngtcp2 - QUIC library
        if(APPLE)
            # macOS with Homebrew (package name: libngtcp2)
            find_path(NGTCP2_INCLUDE_DIR ngtcp2/ngtcp2.h
                PATHS /opt/homebrew/opt/libngtcp2/include /opt/homebrew/include /usr/local/include)
            find_library(NGTCP2_LIBRARY ngtcp2
                PATHS /opt/homebrew/opt/libngtcp2/lib /opt/homebrew/lib /usr/local/lib)
            find_library(NGTCP2_CRYPTO_OPENSSL_LIBRARY ngtcp2_crypto_quictls ngtcp2_crypto_ossl
                PATHS /opt/homebrew/opt/libngtcp2/lib /opt/homebrew/lib /usr/local/lib)
        elseif(WIN32)
            # Windows - vcpkg
            find_path(NGTCP2_INCLUDE_DIR ngtcp2/ngtcp2.h)
            find_library(NGTCP2_LIBRARY ngtcp2)
            find_library(NGTCP2_CRYPTO_OPENSSL_LIBRARY ngtcp2_crypto_quictls ngtcp2_crypto_ossl ngtcp2_crypto_openssl)
        else()
            # Linux
            find_path(NGTCP2_INCLUDE_DIR ngtcp2/ngtcp2.h)
            find_library(NGTCP2_LIBRARY ngtcp2)
            find_library(NGTCP2_CRYPTO_OPENSSL_LIBRARY ngtcp2_crypto_quictls ngtcp2_crypto_ossl ngtcp2_crypto_openssl)
        endif()
    endif()

    if(NOT DEFINED NGHTTP3_ROOT)
        # nghttp3 - HTTP/3 library
        if(APPLE)
            # macOS with Homebrew (package name: libnghttp3)
            find_path(NGHTTP3_INCLUDE_DIR nghttp3/nghttp3.h
                PATHS /opt/homebrew/opt/libnghttp3/include /opt/homebrew/include /usr/local/include)
            find_library(NGHTTP3_LIBRARY nghttp3
                PATHS /opt/homebrew/opt/libnghttp3/lib /opt/homebrew/lib /usr/local/lib)
        elseif(WIN32)
            find_path(NGHTTP3_INCLUDE_DIR nghttp3/nghttp3.h)
            find_library(NGHTTP3_LIBRARY nghttp3)
        else()
            find_path(NGHTTP3_INCLUDE_DIR nghttp3/nghttp3.h)
            find_library(NGHTTP3_LIBRARY nghttp3)
        endif()
    endif()

    # Validate QUIC dependencies
    if(NOT NGTCP2_LIBRARY OR NOT NGTCP2_CRYPTO_OPENSSL_LIBRARY)
        message(FATAL_ERROR "ngtcp2 not found. Install with: brew install ngtcp2 (macOS) or use Docker build with QuicTLS")
    endif()

    if(NOT NGHTTP3_LIBRARY)
        message(FATAL_ERROR "nghttp3 not found. Install with: brew install nghttp3 (macOS) or use Docker build")
    endif()

    set(QUIC_INCLUDE_DIRS ${NGTCP2_INCLUDE_DIR} ${NGHTTP3_INCLUDE_DIR})
    set(QUIC_LIBRARIES ${NGTCP2_LIBRARY} ${NGTCP2_CRYPTO_OPENSSL_LIBRARY} ${NGHTTP3_LIBRARY})

    message(STATUS "QUIC_INCLUDE_DIRS: ${QUIC_INCLUDE_DIRS}")
    message(STATUS "ngtcp2: ${NGTCP2_LIBRARY}")
    message(STATUS "ngtcp2_crypto: ${NGTCP2_CRYPTO_OPENSSL_LIBRARY}")
    message(STATUS "nghttp3: ${NGHTTP3_LIBRARY}")
else()
    message(STATUS "QUIC/HTTP3 support: DISABLED (use -DENABLE_QUIC=ON to enable)")
    set(QUIC_INCLUDE_DIRS "")
    set(QUIC_LIBRARIES "")
endif()

# Include directories
include_directories(
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${SQLite3_INCLUDE_DIRS}
    ${OPENSSL_INCLUDE_DIR}
    ${CJSON_INCLUDE_DIR}
    ${QUIC_INCLUDE_DIRS}
)

# Source files
set(SOURCES
    src/main.c
    src/server.c
    src/api.c
    src/api_utils.c
    src/thread_pool.c
    src/db_pool.c
    src/database.c
    src/auth.c
    src/thumbnail.c
    src/multipart.c
    src/logger.c
    src/bcrypt/crypt_blowfish.c
    src/bcrypt/crypt_gensalt.c
    src/bcrypt/wrapper.c
    src/platform/platform_network.c
    src/platform/platform_thread.c
    src/platform/platform_process.c
    src/platform/platform_fs.c
)

# QUIC source files (conditional)
if(ENABLE_QUIC)
    list(APPEND SOURCES
        src/platform/platform_quic.c
        src/quic/quic_hashtable.c
        src/quic/quic_server.c
        src/quic/quic_connection.c
        src/quic/quic_stream.c
        src/quic/quic_crypto.c
        src/quic/http3_handler.c
    )
endif()

# Create executable
add_executable(ott_server ${SOURCES})

# Link libraries
target_link_libraries(ott_server
    ${CMAKE_THREAD_LIBS_INIT}
    ${SQLite3_LIBRARIES}
    ${OPENSSL_LIBRARIES}
    ${CJSON_LIBRARIES}
    ${QUIC_LIBRARIES}
)

# Platform-specific libraries
if(WIN32)
    target_link_libraries(ott_server ws2_32)
endif()

# Installation rules
install(TARGETS ott_server DESTINATION bin)

# Optional data / public assets
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../public")
    install(DIRECTORY ../public DESTINATION share/ott_server)
endif()

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../data")
    install(DIRECTORY ../data DESTINATION share/ott_server)
endif()

# Optional example env file
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../.env.example")
    install(FILES ../.env.example DESTINATION etc/ott_server)
endif()

# Create required directories
file(MAKE_DIRECTORY ${CMAKE_BINARY_DIR}/public/videos)
file(MAKE_DIRECTORY ${CMAKE_BINARY_DIR}/public/thumbnails)
file(MAKE_DIRECTORY ${CMAKE_BINARY_DIR}/logs)

# Copy configuration file if it exists
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/.env")
    configure_file(.env ${CMAKE_BINARY_DIR}/.env COPYONLY)
elseif(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../.env")
    configure_file(../.env ${CMAKE_BINARY_DIR}/.env COPYONLY)
endif()

# Custom targets
add_custom_target(run
    COMMAND ${CMAKE_BINARY_DIR}/ott_server
    DEPENDS ott_server
    WORKING_DIRECTORY ${CMAKE_BINARY_DIR}
    COMMENT "Running OTT Streaming Server"
)

add_custom_target(clean-all
    COMMAND ${CMAKE_COMMAND} -E remove_directory ${CMAKE_BINARY_DIR}/build
    COMMAND ${CMAKE_COMMAND} -E remove_directory ${CMAKE_BINARY_DIR}/CMakeFiles
    COMMAND ${CMAKE_COMMAND} -E remove ${CMAKE_BINARY_DIR}/CMakeCache.txt
    COMMENT "Cleaning all build files"
)

# Display configuration summary
message(STATUS "")
message(STATUS "==========================================")
message(STATUS "OTT Streaming Server Configuration Summary")
message(STATUS "==========================================")
message(STATUS "Version: ${PROJECT_VERSION}")
message(STATUS "Platform: ${PLATFORM_NAME}")
message(STATUS "Build Type: ${CMAKE_BUILD_TYPE}")
message(STATUS "C Compiler: ${CMAKE_C_COMPILER}")
message(STATUS "SQLite3: ${SQLite3_LIBRARIES}")
message(STATUS "OpenSSL: ${OPENSSL_LIBRARIES}")
message(STATUS "cJSON: ${CJSON_LIBRARIES}")
if(ENABLE_QUIC)
    message(STATUS "QUIC/HTTP3: ENABLED")
    message(STATUS "  ngtcp2: ${NGTCP2_LIBRARY}")
    message(STATUS "  nghttp3: ${NGHTTP3_LIBRARY}")
else()
    message(STATUS "QUIC/HTTP3: DISABLED")
endif()
message(STATUS "==========================================")
message(STATUS "")

# CPack configuration for packaging
set(CPACK_GENERATOR "TGZ;ZIP")
set(CPACK_PACKAGE_NAME "OTT_Streaming_Server")
set(CPACK_PACKAGE_VERSION ${PROJECT_VERSION})
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY ${PROJECT_DESCRIPTION})
set(CPACK_PACKAGE_VENDOR "OTT Streaming")
set(CPACK_PACKAGE_INSTALL_DIRECTORY "ott-streaming-server")
include(CPack)
