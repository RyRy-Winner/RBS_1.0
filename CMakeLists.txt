cmake_minimum_required(VERSION 3.20)
project(ScrEngine)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(POLICY CMP0135)
    cmake_policy(SET CMP0135 NEW)
endif()

# Optional extras — off by default so a fresh template stays small and portable.
option(SCREN_NET "Build LAN networking (easyNetwork + ENet)" OFF)
option(SCREN_WINDOWS_GUI "On Windows, link as a GUI app with no console" OFF)

include(FetchContent)

# Pin a release so clones don't break when raylib master moves.
FetchContent_Declare(
    raylib
    GIT_REPOSITORY https://github.com/raysan5/raylib.git
    GIT_TAG        5.5
)
FetchContent_MakeAvailable(raylib)

set(SCREN_SOURCES
    main.cpp
    program.cpp
    windowSettings.cpp
    draw.cpp
)

if(SCREN_NET)
    FetchContent_Declare(
        enet
        GIT_REPOSITORY https://github.com/zpl-c/enet.git
        GIT_TAG        8647b6eaea881c86471ae29f732620d299fc20d7
    )
    set(ENET_STATIC ON CACHE BOOL "" FORCE)
    set(ENET_SHARED OFF CACHE BOOL "" FORCE)
    set(ENET_TEST OFF CACHE BOOL "" FORCE)
    FetchContent_MakeAvailable(enet)

    # Header-only use: easyNetwork.cpp defines ENET_IMPLEMENTATION.
    # Do not also link enet_static or you get duplicate symbols.
    list(APPEND SCREN_SOURCES "Extra Tools/easyNetwork.cpp")
endif()

add_executable(ScrEngine ${SCREN_SOURCES})
target_link_libraries(ScrEngine PRIVATE raylib)

if(WIN32)
    target_link_libraries(ScrEngine PRIVATE dwmapi)
endif()

if(SCREN_NET)
    target_include_directories(ScrEngine PRIVATE
        "${enet_SOURCE_DIR}/include"
        "${CMAKE_SOURCE_DIR}/Extra Tools"
    )
    target_compile_definitions(ScrEngine PRIVATE SCREN_NET=1)
    if(WIN32)
        target_link_libraries(ScrEngine PRIVATE ws2_32)
    endif()
endif()

# Windows-only GUI subsystem. Never apply MinGW flags on macOS/Linux/MSVC.
if(WIN32 AND SCREN_WINDOWS_GUI)
    if(MINGW)
        target_link_options(ScrEngine PRIVATE -mwindows -Wl,-e,mainCRTStartup)
    elseif(MSVC)
        set_target_properties(ScrEngine PROPERTIES WIN32_EXECUTABLE TRUE)
    endif()
endif()
