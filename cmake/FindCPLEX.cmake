# CPLEX detection module
# Search order:
# 1. CPLEX_DIR CMake variable
# 2. CPLEX_HOME environment variable
# 3. Auto-detection in standard locations

# Initialize search parameters
set(CPLEX_SEARCH_PATHS
    "/opt/ibm/ILOG"
    "$ENV{HOME}/.ibm/ILOG"
    "/Applications"
    "/Applications/CPLEX_Studio*"
    "$ENV{HOME}/Applications/CPLEX_Studio*"
)

# Check environment variable first
if(NOT CPLEX_DIR AND DEFINED ENV{CPLEX_HOME})
    set(CPLEX_DIR $ENV{CPLEX_HOME})
endif()

# Auto-detection logic
if(NOT CPLEX_DIR)
    # Find all CPLEX studio directories
    set(CPLEX_CANDIDATES "")
    foreach(SEARCH_PATH ${CPLEX_SEARCH_PATHS})
        file(GLOB STUDIO_DIRS "${SEARCH_PATH}/CPLEX_Studio*")
        list(APPEND CPLEX_CANDIDATES ${STUDIO_DIRS})
    endforeach()

    # Extract and sort versions (newest first)
    set(VERSIONED_CANDIDATES "")
    foreach(CANDIDATE ${CPLEX_CANDIDATES})
        # Match patterns like CPLEX_Studio_Community2211 or CPLEX_Studio2211
        string(REGEX MATCH "CPLEX_Studio_?(Community)?([0-9]+)" VERSION_STR ${CANDIDATE})
        set(VERSION_NUM ${CMAKE_MATCH_2})
        message(STATUS "Found CPLEX candidate: ${CANDIDATE} | Version: ${VERSION_NUM}")
        
        if(VERSION_NUM AND VERSION_NUM GREATER 0)
            list(APPEND VERSIONED_CANDIDATES "${VERSION_NUM}|${CANDIDATE}")
        endif()
    endforeach()

    # Sort numerically descending
    list(SORT VERSIONED_CANDIDATES COMPARE NATURAL ORDER DESCENDING)

    # Find first valid installation
    foreach(CANDIDATE ${VERSIONED_CANDIDATES})
        string(REPLACE "|" ";" CANDIDATE_PARTS ${CANDIDATE})
        list(GET CANDIDATE_PARTS 1 CANDIDATE_PATH)
        
        # Check required components exist
        if(EXISTS "${CANDIDATE_PATH}/cplex/include" AND 
           EXISTS "${CANDIDATE_PATH}/concert/include")
            set(CPLEX_DIR ${CANDIDATE_PATH})
            break()
        endif()
    endforeach()
endif()

# Set architecture
if(APPLE)
    set(CPLEX_ARCH "x86-64_osx")
elseif(UNIX)
    set(CPLEX_ARCH "x86-64_linux")
endif()

# Set standard variables before validation
set(CPLEX_INCLUDE_DIR "${CPLEX_DIR}/cplex/include")
set(CPLEX_CONCERT_INCLUDE_DIR "${CPLEX_DIR}/concert/include")
set(CPLEX_LIB_DIR "${CPLEX_DIR}/cplex/lib/${CPLEX_ARCH}/static_pic")
set(CPLEX_CONCERT_LIB_DIR "${CPLEX_DIR}/concert/lib/${CPLEX_ARCH}/static_pic")

# Validation and error handling
include(FindPackageHandleStandardArgs)
find_package_handle_standard_args(CPLEX REQUIRED_VARS
    CPLEX_DIR
    CPLEX_ARCH
    CPLEX_INCLUDE_DIR
    CPLEX_LIB_DIR
    CPLEX_CONCERT_INCLUDE_DIR
    CPLEX_CONCERT_LIB_DIR
)

if(CPLEX_FOUND)
    # Verify actual files exist
    if(NOT EXISTS "${CPLEX_INCLUDE_DIR}/ilcplex/cplex.h")
        message(FATAL_ERROR "CPLEX headers missing in: ${CPLEX_INCLUDE_DIR}")
    endif()
    
    if(NOT EXISTS "${CPLEX_LIB_DIR}/libcplex.a")
        message(FATAL_ERROR "CPLEX libraries missing in: ${CPLEX_LIB_DIR}")
    endif()

    # Variables are already in current scope which is parent to caller
    set(CPLEX_DIR ${CPLEX_DIR})
    set(CPLEX_ARCH ${CPLEX_ARCH})
    set(CPLEX_INCLUDE_DIR ${CPLEX_INCLUDE_DIR})
    set(CPLEX_CONCERT_INCLUDE_DIR ${CPLEX_CONCERT_INCLUDE_DIR})
    set(CPLEX_LIB_DIR ${CPLEX_LIB_DIR})
    set(CPLEX_CONCERT_LIB_DIR ${CPLEX_CONCERT_LIB_DIR})
endif()
