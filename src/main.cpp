#include "input/Controls.h"
#include "core/GameConstants.h"
#include "game/Game.h"
#include "graphics/Renderer.h"

#include <GLFW/glfw3.h>
#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <system_error>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#endif

namespace {

struct WindowedPlacement {
    int x = 0;
    int y = 0;
    int width = 0;
    int height = 0;
};

WindowedPlacement windowed;

// The running executable, or an empty path if it cannot be found.
std::filesystem::path executablePath() {
#ifdef _WIN32
    std::wstring buffer(MAX_PATH, L'\0');
    for (;;) {
        const DWORD length = GetModuleFileNameW(nullptr, buffer.data(), static_cast<DWORD>(buffer.size()));
        if (length == 0) {
            return {};
        }
        if (length < buffer.size()) {
            buffer.resize(length);
            return buffer;
        }
        buffer.resize(buffer.size() * 2);  // Truncated: try again with more room.
    }
#else
    std::error_code error;
    std::filesystem::path exe = std::filesystem::read_symlink("/proc/self/exe", error);
    return error ? std::filesystem::path() : exe;
#endif
}

// The path as the narrow string the rest of the game uses, or empty if it cannot be represented
// (on Windows, a name with characters outside the system code page).
std::string toNarrow(const std::filesystem::path& path) {
    try {
        return path.string();
    } catch (const std::exception&) {
        return {};
    }
}

// The folder holding assets/ : next to the executable (copied there by the build), else the source tree.
std::string findDataDir() {
    const std::filesystem::path exe = executablePath();
    std::error_code error;
    if (!exe.empty() && std::filesystem::is_directory(exe.parent_path() / "assets", error)) {
        if (std::string dir = toNarrow(exe.parent_path()); !dir.empty()) {
            return dir;
        }
    }
    return BTB_SOURCE_DIR;
}

// Windows: %APPDATA%\brake-the-bricks\save.txt.
// Elsewhere: $XDG_DATA_HOME/brake-the-bricks/save.txt, by default ~/.local/share/brake-the-bricks/save.txt.
// Empty, which turns saving off, if the variables are not set.
std::string findSavePath() {
    std::filesystem::path dir;
#ifdef _WIN32
    if (const wchar_t* appData = _wgetenv(L"APPDATA"); appData && *appData) {
        dir = appData;
    } else {
        return {};
    }
#else
    if (const char* data = std::getenv("XDG_DATA_HOME"); data && *data) {
        dir = data;
    } else if (const char* home = std::getenv("HOME"); home && *home) {
        dir = std::filesystem::path(home) / ".local" / "share";
    } else {
        return {};
    }
#endif
    return toNarrow(dir / "brake-the-bricks" / "save.txt");
}

// The release build has no console on Windows, so fatal errors are also shown in a message box.
void reportFatalError(const std::string& message) {
    std::cerr << message << '\n';
#ifdef _WIN32
    MessageBoxA(nullptr, message.c_str(), "Brake The Bricks", MB_OK | MB_ICONERROR);
#endif
}

void toggleFullscreen(GLFWwindow* window) {
    if (glfwGetWindowMonitor(window)) {
        glfwSetWindowMonitor(window, nullptr, windowed.x, windowed.y, windowed.width, windowed.height, GLFW_DONT_CARE);
        return;
    }
    glfwGetWindowPos(window, &windowed.x, &windowed.y);
    glfwGetWindowSize(window, &windowed.width, &windowed.height);
    GLFWmonitor* monitor = glfwGetPrimaryMonitor();
    const GLFWvidmode* mode = glfwGetVideoMode(monitor);
    glfwSetWindowMonitor(window, monitor, 0, 0, mode->width, mode->height, mode->refreshRate);
}

// What the window's callbacks talk to.
struct Input {
    btb::Game& game;
    btb::Controls& controls;
};

Input& inputOf(GLFWwindow* window) {
    return *static_cast<Input*>(glfwGetWindowUserPointer(window));
}

void onKey(GLFWwindow* window, int key, int /*scancode*/, int action, int /*mods*/) {
    if (action != GLFW_PRESS) {
        return;
    }
    if (key == GLFW_KEY_F11) {
        inputOf(window).game.toggleFullscreen();  // the main loop makes the window follow
        return;
    }
    inputOf(window).game.onKeyPress(key);
}

void onMouseButton(GLFWwindow* window, int button, int action, int /*mods*/) {
    if (button == GLFW_MOUSE_BUTTON_LEFT && action == GLFW_PRESS) {
        inputOf(window).controls.onClick();
    }
}

// Switching to another window pauses the game; it waits for the player to resume it.
void onFocus(GLFWwindow* window, int focused) {
    inputOf(window).controls.onFocus(focused == GLFW_TRUE);
}

}  // namespace

int main() {
    glfwSetErrorCallback([](int code, const char* description) {
        std::cerr << "GLFW error " << code << ": " << description << '\n';
    });
    if (!glfwInit()) {
        reportFatalError("Could not start GLFW.");
        return 1;
    }

    // 80% of the screen, 16:9 like the field; the picture is letterboxed if the window is resized.
    int width = 1280;
    int height = 720;
    if (const GLFWvidmode* mode = glfwGetVideoMode(glfwGetPrimaryMonitor())) {
        width = std::min(mode->width * 4 / 5, mode->height * 4 / 5 * 16 / 9);
        height = width * 9 / 16;
    }

    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 2);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 1);
    GLFWwindow* window = glfwCreateWindow(width, height, "Brake The Bricks 2", nullptr, nullptr);
    if (!window) {
        reportFatalError("Could not open an OpenGL 2.1 window. Check that the graphics driver is installed.");
        glfwTerminate();
        return 1;
    }
    glfwMakeContextCurrent(window);
    glfwSwapInterval(1);

    int exitCode = 0;
    try {
        btb::Game game(findDataDir(), findSavePath());
        btb::Controls controls(window, game);
        Input input{game, controls};
        glfwSetWindowUserPointer(window, &input);
        glfwSetKeyCallback(window, onKey);
        glfwSetMouseButtonCallback(window, onMouseButton);
        glfwSetWindowFocusCallback(window, onFocus);

        double last = glfwGetTime();
        while (!glfwWindowShouldClose(window)) {
            glfwPollEvents();
            const btb::PaddleInput paddle = controls.poll();
            if (game.quitRequested()) {
                break;
            }
            if (game.fullscreen() != (glfwGetWindowMonitor(window) != nullptr)) {
                toggleFullscreen(window);
            }

            double now = glfwGetTime();
            game.update(now - last, paddle);
            last = now;

            int framebufferWidth = 0;
            int framebufferHeight = 0;
            glfwGetFramebufferSize(window, &framebufferWidth, &framebufferHeight);
            gfx::beginFrame(framebufferWidth, framebufferHeight);
            game.draw();
            glfwSwapBuffers(window);
        }
        glfwSetKeyCallback(window, nullptr);
        glfwSetMouseButtonCallback(window, nullptr);
        glfwSetWindowFocusCallback(window, nullptr);
        game.save();
    } catch (const std::exception& error) {
        reportFatalError(error.what());
        exitCode = 1;
    }

    glfwDestroyWindow(window);
    glfwTerminate();
    return exitCode;
}
