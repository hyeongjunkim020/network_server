# FindCJSON.cmake - Find cJSON library
#
# This module defines:
#  CJSON_FOUND - System has cJSON
#  CJSON_INCLUDE_DIRS - The cJSON include directories
#  CJSON_LIBRARIES - The libraries needed to use cJSON

find_path(CJSON_INCLUDE_DIR
    NAMES cjson/cJSON.h cJSON.h
    PATHS
        /usr/include
        /usr/local/include
        /opt/local/include
        /opt/homebrew/include
        /opt/homebrew/opt/cjson/include
        ${CMAKE_PREFIX_PATH}/include
        $ENV{CJSON_ROOT}/include
)

find_library(CJSON_LIBRARY
    NAMES cjson cJSON
    PATHS
        /usr/lib
        /usr/local/lib
        /opt/local/lib
        /opt/homebrew/lib
        /opt/homebrew/opt/cjson/lib
        ${CMAKE_PREFIX_PATH}/lib
        $ENV{CJSON_ROOT}/lib
)

include(FindPackageHandleStandardArgs)
find_package_handle_standard_args(CJSON DEFAULT_MSG CJSON_LIBRARY CJSON_INCLUDE_DIR)

if(CJSON_FOUND)
    set(CJSON_LIBRARIES ${CJSON_LIBRARY})
    set(CJSON_INCLUDE_DIRS ${CJSON_INCLUDE_DIR})
endif()

mark_as_advanced(CJSON_INCLUDE_DIR CJSON_LIBRARY)