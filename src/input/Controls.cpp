#include "input/Controls.h"

#include "graphics/Renderer.h"

#include <algorithm>
#include <cmath>

namespace btb {
namespace {

// A stick at rest is never quite at 0, and few reach 1 when pushed all the way.
constexpr float kStickDeadZone = 0.2f;
constexpr float kStickFull = 0.95f;
// In menus, how far to tilt the stick to change the choice, and how far back before it can change again.
constexpr float kStickTilt = 0.6f;
constexpr float kStickRelease = 0.4f;

// How far the mouse has to move, in window pixels, to take the paddle over from the keys or a gamepad,
// so that bumping the table does not.
constexpr double kMouseTakeover = 8.0;
// The click that brings the window to the front should not also resume the game.
constexpr double kFocusClickSeconds = 0.2;

float stickDirection(float axis) {
    const float amount = std::clamp((std::abs(axis) - kStickDeadZone) / (kStickFull - kStickDeadZone), 0.0f, 1.0f);
    return std::copysign(amount, axis);
}

}  // namespace

Controls::Controls(GLFWwindow* window, Game& game) : window_(window), game_(game) {
    glfwGetCursorPos(window_, &lastMouseX_, &lastMouseY_);
    restMouseX_ = lastMouseX_;
}

PaddleInput Controls::poll() {
    const bool focused = glfwGetWindowAttrib(window_, GLFW_FOCUSED) == GLFW_TRUE;
    const float padDirection = applyGamepad(readGamepads(), focused);
    const float keyDirection = arrowKeys();

    PaddleInput input;
    input.direction = keyDirection != 0.0f ? keyDirection : padDirection;
    if (focused) {
        pollMouse(input.direction != 0.0f);
    }
    if (mouseMovesPaddle_) {
        int width = 0;
        int height = 0;
        glfwGetWindowSize(window_, &width, &height);
        input.targetX = gfx::toField(lastMouseX_, lastMouseY_, width, height).x;
    }

    const int cursor = game_.paddleMoves() ? GLFW_CURSOR_HIDDEN : GLFW_CURSOR_NORMAL;
    if (glfwGetInputMode(window_, GLFW_CURSOR) != cursor) {
        glfwSetInputMode(window_, GLFW_CURSOR, cursor);
    }
    return input;
}

float Controls::arrowKeys() const {
    float direction = 0.0f;
    if (glfwGetKey(window_, GLFW_KEY_LEFT) == GLFW_PRESS) {
        direction -= 1.0f;
    }
    if (glfwGetKey(window_, GLFW_KEY_RIGHT) == GLFW_PRESS) {
        direction += 1.0f;
    }
    return direction;
}

void Controls::pollMouse(bool otherControlsUsed) {
    // Asked for rather than taken from cursor events, which stop at the edge of the window.
    double x = 0.0;
    double y = 0.0;
    glfwGetCursorPos(window_, &x, &y);
    const bool moved = x != lastMouseX_ || y != lastMouseY_;
    lastMouseX_ = x;
    lastMouseY_ = y;

    if (otherControlsUsed) {
        mouseMovesPaddle_ = false;
        restMouseX_ = x;
    } else if (std::abs(x - restMouseX_) >= kMouseTakeover) {
        mouseMovesPaddle_ = true;
    }
    if (moved) {
        int width = 0;
        int height = 0;
        glfwGetWindowSize(window_, &width, &height);
        const gfx::Point point = gfx::toField(x, y, width, height);
        game_.onMouseMove(point.x, point.y);
    }
}

void Controls::onClick() {
    if (glfwGetTime() - focusTime_ < kFocusClickSeconds) {
        return;
    }
    double x = 0.0;
    double y = 0.0;
    int width = 0;
    int height = 0;
    glfwGetCursorPos(window_, &x, &y);
    glfwGetWindowSize(window_, &width, &height);
    const gfx::Point point = gfx::toField(x, y, width, height);
    game_.onClick(point.x, point.y);
}

void Controls::onFocus(bool focused) {
    if (focused) {
        focusTime_ = glfwGetTime();
    } else {
        game_.pause();
    }
}

GLFWgamepadstate Controls::readGamepads() {
    GLFWgamepadstate all{};
    for (int id = GLFW_JOYSTICK_1; id <= GLFW_JOYSTICK_LAST; ++id) {
        GLFWgamepadstate pad;
        if (!glfwGetGamepadState(id, &pad)) {
            continue;
        }
        for (int button = 0; button <= GLFW_GAMEPAD_BUTTON_LAST; ++button) {
            all.buttons[button] = all.buttons[button] | pad.buttons[button];
        }
        for (int axis : {GLFW_GAMEPAD_AXIS_LEFT_X, GLFW_GAMEPAD_AXIS_LEFT_Y}) {
            if (std::abs(pad.axes[axis]) > std::abs(all.axes[axis])) {
                all.axes[axis] = pad.axes[axis];
            }
        }
    }
    return all;
}

float Controls::applyGamepad(const GLFWgamepadstate& pad, bool focused) {
    const GLFWgamepadstate last = lastPad_;
    const float tilt = std::max(std::abs(pad.axes[GLFW_GAMEPAD_AXIS_LEFT_X]), std::abs(pad.axes[GLFW_GAMEPAD_AXIS_LEFT_Y]));
    const bool tilted = tilt > (stickWasTilted_ ? kStickRelease : kStickTilt);
    const bool flicked = tilted && !stickWasTilted_;
    const float stickX = pad.axes[GLFW_GAMEPAD_AXIS_LEFT_X];
    const float stickY = pad.axes[GLFW_GAMEPAD_AXIS_LEFT_Y];
    // Remembered without the focus too, so a button held while coming back does not count as pressed.
    lastPad_ = pad;
    stickWasTilted_ = tilted;
    if (!focused) {
        return 0.0f;  // gamepads can be read from behind other windows, but they are not meant for us then
    }

    auto pressed = [&](int button) { return pad.buttons[button] && !last.buttons[button]; };
    if (game_.menuOpen()) {
        // The stick counts in the direction it was pushed furthest; down is positive.
        const bool across = std::abs(stickX) > std::abs(stickY);
        if (pressed(GLFW_GAMEPAD_BUTTON_DPAD_UP) || (flicked && !across && stickY < 0.0f)) {
            game_.onKeyPress(GLFW_KEY_UP);
        }
        if (pressed(GLFW_GAMEPAD_BUTTON_DPAD_DOWN) || (flicked && !across && stickY > 0.0f)) {
            game_.onKeyPress(GLFW_KEY_DOWN);
        }
        if (pressed(GLFW_GAMEPAD_BUTTON_DPAD_LEFT) || (flicked && across && stickX < 0.0f)) {
            game_.onKeyPress(GLFW_KEY_LEFT);
        }
        if (pressed(GLFW_GAMEPAD_BUTTON_DPAD_RIGHT) || (flicked && across && stickX > 0.0f)) {
            game_.onKeyPress(GLFW_KEY_RIGHT);
        }
    }
    if (pressed(GLFW_GAMEPAD_BUTTON_A)) {
        game_.onMainButton();
    }
    if (pressed(GLFW_GAMEPAD_BUTTON_B)) {
        game_.onBackButton();
    }
    if (pressed(GLFW_GAMEPAD_BUTTON_Y)) {
        game_.onKeyPress(GLFW_KEY_H);
    }
    if (pressed(GLFW_GAMEPAD_BUTTON_START)) {
        game_.onKeyPress(GLFW_KEY_ENTER);
    }
    if (pressed(GLFW_GAMEPAD_BUTTON_BACK)) {
        game_.onKeyPress(GLFW_KEY_ESCAPE);
    }

    const int dpad = pad.buttons[GLFW_GAMEPAD_BUTTON_DPAD_RIGHT] - pad.buttons[GLFW_GAMEPAD_BUTTON_DPAD_LEFT];
    return dpad != 0 ? static_cast<float>(dpad) : stickDirection(stickX);
}

}  // namespace btb
