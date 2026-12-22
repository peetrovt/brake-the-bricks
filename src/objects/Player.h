#pragma once

#include "core/Rect.h"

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
    static constexpr float kFollowRate = 40.0f;  // per second; higher keeps closer to the mouse
    static constexpr float kFollowSpeed = 6000.0f;  // top speed when following the mouse
    static constexpr float kWallBounce = 0.3f;   // share of its speed the paddle keeps when it rebounds off a wall

    Player() { reset(); }

    // Back to the normal size, centred.
    void reset();
    // `direction` is from -1 (full speed left) to 1 (full speed right). The player pushes the paddle against
    // friction, so it speeds up smoothly towards that share of kSpeed, and stops at once when let go (0).
    void move(float direction, float seconds);
    // Glides towards having its centre at `targetX`, or as near as the walls allow.
    void moveTowards(float targetX, float seconds);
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
