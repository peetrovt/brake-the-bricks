#pragma once

#include "game/Game.h"

#include <GLFW/glfw3.h>

namespace btb {

// Turns the state of the arrow keys, the mouse and any gamepads into calls to the game.
// Single key presses arrive through Game::onKeyPress instead.
class Controls {
public:
    Controls(GLFWwindow* window, Game& game);

    // Call once a frame, after glfwPollEvents. Returns how to move the paddle.
    PaddleInput poll();
    void onClick();
    void onFocus(bool focused);

private:
    // All connected gamepads as one: the buttons held on any of them and the stick pushed furthest.
    static GLFWgamepadstate readGamepads();
    // Presses the buttons that were not down last time. Returns the paddle direction.
    float applyGamepad(const GLFWgamepadstate& pad, bool focused);
    float arrowKeys() const;
    void pollMouse(bool otherControlsUsed);

    GLFWwindow* window_;
    Game& game_;
    GLFWgamepadstate lastPad_{};
    bool stickWasTilted_ = false;

    double lastMouseX_ = 0.0;
    double lastMouseY_ = 0.0;
    // Where the mouse was when the keys or a gamepad last moved the paddle.
    double restMouseX_ = 0.0;
    bool mouseMovesPaddle_ = false;
    double focusTime_ = 0.0;  // when the window last got the focus
};

}  // namespace btb
