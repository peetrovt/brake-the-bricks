#pragma once

#include "core/Rect.h"

namespace btb {

// The stones of the art pack. Jade always drops a power-up, gold is worth extra points and obsidian never breaks.
// The ones after it were added for this game: an explosive brick breaks its neighbours, a moving one slides sideways
// and a healing one mends its cracks if it is left alone. Breaking the last key brick of a level turns its obsidian
// into open obsidian, which breaks in one hit.
// The numbers are written to the save file: add new ones at the end.
enum class BrickType { Sandstone, Limestone, Granite, Jade, Gold, Obsidian, Explosive, Moving, Healing, Key, OpenObsidian };
constexpr int kBrickTypeCount = 11;
constexpr int kMaxBrickVariants = 4;
constexpr int kMaxBrickHits = 3;

// How many hits a type takes. The art pack's stones have a sprite for each crack stage; the newer types are drawn
// with the crack overlays on top.
int brickMaxHits(BrickType type);
// How many differently carved sprites a type has.
int brickVariants(BrickType type);

struct Brick {
    static constexpr float kWidth = 128.0f;
    static constexpr float kHeight = 48.0f;
    static constexpr float kMovingSpeed = 110.0f;  // pixels per second
    static constexpr float kHealSeconds = 3.0f;    // how long a healing brick waits before mending a crack

    float x;
    float y;
    BrickType type;
    int variant;
    int hitsLeft;
    float hitSeconds = -1.0f;  // time since the last hit that did not break it; negative when not animating
    float vx = 0.0f;           // pixels per second, positive is right; only moving bricks move
    float healSeconds = 0.0f;  // time since the last hit or mended crack; healing bricks mend when it passes kHealSeconds

    // An undamaged brick. `variant` is below brickVariants(type).
    static Brick make(float x, float y, BrickType type, int variant);

    // Returns true when the hit destroys the brick. `smash` (fireball) breaks tough bricks at once.
    bool hit(bool smash);

    bool unbreakable() const { return type == BrickType::Obsidian; }
    // Obsidian, open or not, does not have to be broken to finish a level.
    bool needed() const { return type != BrickType::Obsidian && type != BrickType::OpenObsidian; }
    int cracks() const { return brickMaxHits(type) - hitsLeft; }
    Rect rect() const { return {x, y, kWidth, kHeight}; }
    float centerX() const { return x + kWidth * 0.5f; }
    float centerY() const { return y + kHeight * 0.5f; }
};

}  // namespace btb
