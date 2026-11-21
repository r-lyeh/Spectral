cmake_minimum_required(VERSION 3.15...${CMAKE_VERSION})
set(CMAKE_MSVC_RUNTIME_LIBRARY MultiThreaded)
project(Spectral LANGUAGES C CXX)

include(FetchContent)
set(SDL_STATIC ON CACHE BOOL "" FORCE)
set(SDL_SHARED OFF CACHE BOOL "" FORCE)
set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
FetchContent_Declare(SDL3 GIT_REPOSITORY https://github.com/libsdl-org/SDL GIT_TAG release-3.4.18 GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(SDL3)

# release, not a developer build. see DEV in src/app.c
string(REPLACE "/DNDEBUG" "/DNDEBUG=3" CMAKE_C_FLAGS_RELEASE "${CMAKE_C_FLAGS_RELEASE}")
string(REPLACE "/DNDEBUG" "/DNDEBUG=3" CMAKE_CXX_FLAGS_RELEASE "${CMAKE_CXX_FLAGS_RELEASE}")

add_executable(Spectral ../src/app.c ../src/backend/sys_window.cc)
target_include_directories(Spectral PRIVATE ../src)
target_link_libraries(Spectral PRIVATE SDL3::SDL3-static)
target_compile_options(Spectral PRIVATE /GL /GF /arch:AVX2)
target_compile_definitions(Spectral PRIVATE main=WinMain $<$<CONFIG:Release>:FLAGS=FLAGS_REL>)
target_link_options(Spectral PRIVATE /SUBSYSTEM:WINDOWS)
