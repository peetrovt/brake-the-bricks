cmake_minimum_required(VERSION 3.10)
project(brake_the_bricks C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE "Release" CACHE STRING "Choose the type of build (Debug or Release)" FORCE)
endif()

set(OpenGL_GL_PREFERENCE GLVND)
find_package(OpenGL QUIET)
find_package(glfw3 3.3 QUIET)
if(NOT OPENGL_FOUND OR NOT glfw3_FOUND)
    if(WIN32)
        set(BTB_INSTALL_HINT
            "On Windows install GLFW with MSYS2 (in the UCRT64 shell):\n"
            "    pacman -S mingw-w64-ucrt-x86_64-glfw\n"
            "or with vcpkg, then pass -DCMAKE_TOOLCHAIN_FILE=<vcpkg>/scripts/buildsystems/vcpkg.cmake:\n"
            "    vcpkg install glfw3:x64-windows\n")
    else()
        set(BTB_INSTALL_HINT
            "On Ubuntu/Debian install them with:\n"
            "    sudo apt install libglfw3-dev libgl1-mesa-dev\n")
    endif()
    string(CONCAT BTB_INSTALL_HINT ${BTB_INSTALL_HINT})
    message(FATAL_ERROR
        "Brake The Bricks needs the OpenGL and GLFW development files (headers and libraries).\n"
        "${BTB_INSTALL_HINT}"
        "then delete build/CMakeCache.txt and configure again.")
endif()

# Sound: miniaudio opens the output device (it loads ALSA/PulseAudio, or WASAPI on Windows, at run time, so no
# -dev packages are needed)
# and stb_vorbis decodes the .ogg files. Third-party code, so built without our warnings.
find_package(Threads REQUIRED)
add_library(btb_audio_backend STATIC
    third_party/miniaudio/miniaudio_impl.c
    third_party/stb/stb_vorbis.c
)
target_include_directories(btb_audio_backend PUBLIC third_party)
target_compile_definitions(btb_audio_backend PUBLIC
    MA_NO_DECODING MA_NO_ENCODING MA_NO_GENERATION MA_NO_RESOURCE_MANAGER MA_NO_NODE_GRAPH MA_NO_ENGINE)
if(MSVC)
    target_compile_options(btb_audio_backend PRIVATE /w)
else()
    target_compile_options(btb_audio_backend PRIVATE -w)
endif()
target_link_libraries(btb_audio_backend PUBLIC Threads::Threads ${CMAKE_DL_LIBS})
if(NOT WIN32)
    target_link_libraries(btb_audio_backend PUBLIC m)  # The maths library is part of the C runtime on Windows.
endif()

add_executable(brake_the_bricks
    src/main.cpp
    src/audio/Audio.cpp
    src/core/Random.cpp
    src/game/Game.cpp
    src/game/GameRules.cpp
    src/game/HighScores.cpp
    src/game/Level.cpp
    src/game/Menus.cpp
    src/game/Replay.cpp
    src/game/SaveFile.cpp
    src/game/ScoreBoard.cpp
    src/game/Settings.cpp
    src/graphics/Animation.cpp
    src/graphics/Art.cpp
    src/graphics/Renderer.cpp
    src/input/Controls.cpp
    src/objects/Ball.cpp
    src/objects/Brick.cpp
    src/objects/Player.cpp
    src/objects/PowerUp.cpp
    src/view/Hud.cpp
    src/view/View.cpp
    src/view/Visuals.cpp
)
target_include_directories(brake_the_bricks PRIVATE src third_party)
target_link_libraries(brake_the_bricks PRIVATE OpenGL::GL glfw btb_audio_backend)
if(MSVC)
    # _CRT_SECURE_NO_WARNINGS: getenv, fopen and friends (also used by stb) are fine here.
    target_compile_options(brake_the_bricks PRIVATE /W3 /utf-8)
    target_compile_definitions(brake_the_bricks PRIVATE _CRT_SECURE_NO_WARNINGS)
else()
    target_compile_options(brake_the_bricks PRIVATE -Wall -Wextra)
endif()
if(WIN32)
    # A windowed program with no console behind it. MSVC still starts it at main() instead of WinMain().
    set_target_properties(brake_the_bricks PROPERTIES WIN32_EXECUTABLE TRUE)
    if(MSVC)
        set_property(TARGET brake_the_bricks APPEND_STRING PROPERTY LINK_FLAGS " /ENTRY:mainCRTStartup")
    endif()
endif()
# Used when the executable runs from somewhere without the art next to it.
target_compile_definitions(brake_the_bricks PRIVATE BTB_SOURCE_DIR="${CMAKE_SOURCE_DIR}")


add_custom_target(copy_assets ALL
    COMMAND ${CMAKE_COMMAND} -E remove_directory ${CMAKE_CURRENT_BINARY_DIR}/assets
    COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_SOURCE_DIR}/assets ${CMAKE_CURRENT_BINARY_DIR}/assets)
add_dependencies(brake_the_bricks copy_assets)
