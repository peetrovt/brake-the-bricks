#pragma once

#include <optional>

namespace btb {

// How the player is moving the paddle.
struct PaddleInput {
    float direction = 0.0f;        // -1 (left) to 1 (right), from the arrow keys or a gamepad
    std::optional<float> targetX;  // where the mouse wants the paddle's centre; used while direction is 0
};

}  // namespace btb
