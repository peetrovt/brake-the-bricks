#pragma once

#include "core/Rect.h"

namespace btb {

// One per powerups/powerup_*.png. The numbers are written to the save file: add new ones at the end.
enum class PowerUpKind { ExtraLife, Multiball, Expand, Shrink, Laser, Fireball, Slow, Bonus, Sticky };
constexpr int kPowerUpKindCount = 9;

// A bonus orb that drops from a broken brick and takes effect when the paddle catches it.
struct PowerUp {
    static constexpr float kRadius = 32.0f;

    float x;  // centre
    float y;
    float speed;  // pixels per second
    PowerUpKind kind;

    static PowerUp make(float x, float y, PowerUpKind kind);
    // A random kind; helpful power-ups are more likely than harmful ones.
    // Without `allowMultiball` the other kinds share its chance.
    static PowerUp makeRandom(float x, float y, bool allowMultiball);

    Rect rect() const { return {x - kRadius, y - kRadius, 2.0f * kRadius, 2.0f * kRadius}; }
};

const char* powerUpName(PowerUpKind kind);
const char* powerUpDescription(PowerUpKind kind);

}  // namespace btb
