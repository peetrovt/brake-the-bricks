#pragma once

#include "Rect.h"

namespace btb {

// Matches paddle_short.png, paddle_normal.png and paddle_long.png.
enum class PaddleSize { Short, Normal, Wide };

// The paddle.
class Player {
public:
    static constexpr float kHeight = 48.0f;
    static constexpr float kTop = 986.0f;
    static constexpr float kSpeed = 1400.0f;     // top speed, pixels per second
    static constexpr float kFriction = 8.0f;     // per second; higher reaches top speed sooner
    static constexpr float kWallBounce = 0.3f;   // share of its speed the paddle keeps when it rebounds off a wall

    Player() { reset(); }

    // Back to the normal size, centred.
    void reset();
    // `direction` is -1 (left), 0 or 1 (right). The player pushes the paddle against friction, so it
    // speeds up smoothly towards kSpeed, and stops at once when let go.
    void move(int direction, float seconds);
    void grow();
    void shrink();
    // Puts back a paddle from a saved game.
    void restore(float centerX, PaddleSize size);

    PaddleSize size() const { return size_; }
    float centerX() const { return centerX_; }
    float velocity() const { return velocity_; }
    float width() const;
    Rect rect() const { return {centerX_ - width() * 0.5f, kTop, width(), kHeight}; }

private:
    void keepInsideField();

    float centerX_ = 0.0f;
    float velocity_ = 0.0f;  // pixels per second, positive is right
    PaddleSize size_ = PaddleSize::Normal;
};

}  // namespace btb
