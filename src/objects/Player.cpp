#include "objects/Player.h"

#include "core/GameConstants.h"

#include <algorithm>
#include <cmath>

namespace btb {

void Player::reset() {
    size_ = PaddleSize::Normal;
    centerX_ = kFieldWidth * 0.5f;
    velocity_ = 0.0f;
}

void Player::move(float direction, float seconds) {
    // Push force minus friction drag; the two balance at kSpeed.
    const float push = direction * kSpeed * kFriction;
    velocity_ += (push - kFriction * velocity_) * seconds;
    if (direction == 0.0f) {
        velocity_ = 0.0f;  // letting go of the key stops the paddle at once
    }
    centerX_ += velocity_ * seconds;
    keepInsideField();
}

void Player::moveTowards(float targetX, float seconds) {
    const float half = width() * 0.5f;
    const float distance = std::clamp(targetX, kWallLeft + half, kWallRight - half) - centerX_;
    if (std::abs(distance) < 0.5f) {
        centerX_ += distance;
        velocity_ = 0.0f;
    } else {
        // Not straight there: the mouse is read once a frame, and jumping would make the speed, which
        // tilts the ball, come in bursts.
        velocity_ = std::clamp(distance * kFollowRate, -kFollowSpeed, kFollowSpeed);
        centerX_ += velocity_ * seconds;
    }
    keepInsideField();
}

void Player::grow() {
    if (size_ != PaddleSize::Wide) {
        size_ = static_cast<PaddleSize>(static_cast<int>(size_) + 1);
        keepInsideField();
    }
}

void Player::shrink() {
    if (size_ != PaddleSize::Short) {
        size_ = static_cast<PaddleSize>(static_cast<int>(size_) - 1);
    }
}

void Player::restore(float centerX, PaddleSize size) {
    size_ = size;
    centerX_ = centerX;
    velocity_ = 0.0f;
    keepInsideField();
}

float Player::width() const {
    switch (size_) {
        case PaddleSize::Short:
            return 176.0f;
        case PaddleSize::Wide:
            return 352.0f;
        default:
            return 256.0f;
    }
}

void Player::keepInsideField() {
    const float half = width() * 0.5f;
    const float clamped = std::clamp(centerX_, kWallLeft + half, kWallRight - half);
    if (clamped != centerX_) {
        // Rebound off the wall, losing most of the speed.
        if ((clamped > centerX_) == (velocity_ < 0.0f)) {
            velocity_ = -velocity_ * kWallBounce;
        }
        centerX_ = clamped;
    }
}

}  // namespace btb
