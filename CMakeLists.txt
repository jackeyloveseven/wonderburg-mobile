cmake_minimum_required(VERSION 3.16)
project(wonderburg LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(NOT DEFINED SDL2_SOURCE_DIR)
    set(SDL2_SOURCE_DIR "D:/software/cpp-tools/SDL2" CACHE PATH "Path to SDL2 source")
endif()

if(ANDROID)
    set(SDL_SHARED ON CACHE BOOL "" FORCE)
    set(SDL_STATIC OFF CACHE BOOL "" FORCE)
else()
    set(SDL_SHARED OFF CACHE BOOL "" FORCE)
    set(SDL_STATIC ON CACHE BOOL "" FORCE)
endif()
set(SDL_TEST OFF CACHE BOOL "" FORCE)
set(SDL2_DISABLE_INSTALL ON CACHE BOOL "" FORCE)

add_subdirectory("${SDL2_SOURCE_DIR}" "${CMAKE_BINARY_DIR}/SDL2" EXCLUDE_FROM_ALL)

file(GLOB SEXY_SOURCES CONFIGURE_DEPENDS "src/sexy/*.cpp")
file(GLOB GAME_SOURCES CONFIGURE_DEPENDS "src/game/*.cpp")

set(APP_SOURCES
    src/main.cpp
    ${SEXY_SOURCES}
    ${GAME_SOURCES}
    third_party/pugixml.cpp
    third_party/stb_impl.cpp
    third_party/stb_vorbis.c
)

if(ANDROID)
    set(APP_TARGET main)
    add_library(${APP_TARGET} SHARED ${APP_SOURCES})
    target_link_libraries(${APP_TARGET} PRIVATE SDL2 SDL2main log android GLESv2)
else()
    set(APP_TARGET wonderburg)
    add_executable(${APP_TARGET} ${APP_SOURCES})
    target_link_libraries(${APP_TARGET} PRIVATE SDL2::SDL2-static SDL2::SDL2main)
    if(WIN32)
        target_link_libraries(${APP_TARGET} PRIVATE winmm imm32 version setupapi)
        if(MINGW)
            target_link_options(${APP_TARGET} PRIVATE -static -static-libgcc -static-libstdc++ -mconsole)
        endif()
    endif()
    set_target_properties(${APP_TARGET} PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}"
    )
endif()

target_include_directories(${APP_TARGET} PRIVATE
    src
    third_party
    "${SDL2_SOURCE_DIR}/include"
)
