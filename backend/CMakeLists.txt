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

# OpenSSL
if(APPLE)
    # macOS with Homebrew
    set(OPENSSL_ROOT_DIR /opt/homebrew/opt/openssl@3)
    set(OPENSSL_INCLUDE_DIR ${OPENSSL_ROOT_DIR}/include)
    set(OPENSSL_LIBRARIES ${OPENSSL_ROOT_DIR}/lib/libssl.dylib ${OPENSSL_ROOT_DIR}/lib/libcrypto.dylib)
else()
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

# Include directories
include_directories(
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${SQLite3_INCLUDE_DIRS}
    ${OPENSSL_INCLUDE_DIR}
    ${CJSON_INCLUDE_DIR}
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
    src/bcrypt/crypt_blowfish.c
    src/bcrypt/crypt_gensalt.c
    src/bcrypt/wrapper.c
    src/platform/platform_network.c
    src/platform/platform_thread.c
    src/platform/platform_process.c
    src/platform/platform_fs.c
)

# Create executable
add_executable(ott_server ${SOURCES})

# Link libraries
target_link_libraries(ott_server
    ${CMAKE_THREAD_LIBS_INIT}
    ${SQLite3_LIBRARIES}
    ${OPENSSL_LIBRARIES}
    ${CJSON_LIBRARIES}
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
