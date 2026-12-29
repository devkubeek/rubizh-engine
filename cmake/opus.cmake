# UA build: Opus, the codec of the voice between friends (UATalkDriver.cpp). BSD licence, compatible with the GPL.
if(SAGE_USE_MINIAUDIO AND NOT EMSCRIPTEN)
    include(FetchContent)
    set(OPUS_BUILD_SHARED_LIBRARY OFF CACHE BOOL "" FORCE)
    set(OPUS_BUILD_TESTING OFF CACHE BOOL "" FORCE)
    set(OPUS_BUILD_PROGRAMS OFF CACHE BOOL "" FORCE)
    set(OPUS_INSTALL_PKG_CONFIG_MODULE OFF CACHE BOOL "" FORCE)
    set(OPUS_INSTALL_CMAKE_CONFIG_MODULE OFF CACHE BOOL "" FORCE)
    FetchContent_Declare(
        opus
        URL "https://github.com/xiph/opus/releases/download/v1.5.2/opus-1.5.2.tar.gz"
        URL_HASH SHA256=65c1d2f78b9f2fb20082c38cbe47c951ad5839345876e46941612ee87f9a7ce1
        EXCLUDE_FROM_ALL
    )
    set(UA_SAVED_SHARED ${BUILD_SHARED_LIBS})
    set(BUILD_SHARED_LIBS OFF)
    FetchContent_MakeAvailable(opus)
    set(BUILD_SHARED_LIBS ${UA_SAVED_SHARED})
endif()
