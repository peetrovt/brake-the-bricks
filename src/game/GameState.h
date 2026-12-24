#pragma once

#include "core/GameConstants.h"
#include "objects/Ball.h"
#include "objects/Brick.h"
#include "objects/Player.h"
#include "objects/PowerUp.h"

#include <array>
#include <vector>

namespace btb {

// The numbers are written to the save file: add new ones at the end.
enum class Phase {
    Ready,          // before the first launch: the ball sits on the paddle
    Playing,
    Paused,
    LifeLost,       // the ball sits on the paddle until Enter
    LevelComplete,
    GameOver,
    Won,  // the last level is cleared; Enter goes on to endless mode
};

// Power-ups that last for a while. Saved in this order: add new ones at the end and raise the save version.
enum class Effect { Fireball, Laser, Slow, Sticky };
constexpr int kEffectCount = 4;
// In Effect order: how long each lasts.
constexpr std::array<float, kEffectCount> kEffectSeconds = {12.0f, 12.0f, 10.0f, 15.0f};

struct Laser {
    static constexpr float kSpeed = 1500.0f;
    // The hitbox: the bright core of the 16x64 laser_shot sprite, whose ends fade out.
    static constexpr float kWidth = 6.0f;
    static constexpr float kHeight = 48.0f;

    float x;  // centre
    float y;  // top of the hitbox
};

// Everything the rules depend on, which is also what a saved game holds.
struct GameState {
    Phase phase = Phase::Ready;
    int levelIndex = 0;
    int lives = kPlayerDefaultLives;
    int score = 0;
    int levelStartScore = 0;  // the score when the level began, which restarting it goes back to
    unsigned endlessSeed = 0;  // the layout of the endless round being played; levelIndex past the last level is endless
    Player player;
    float previousPaddleX = 0.0f;  // before the last game step, like Ball::previousX; not saved
    std::vector<Ball> balls;
    std::vector<Brick> bricks;
    std::vector<PowerUp> powerUps;
    std::vector<Laser> lasers;
    std::array<float, kEffectCount> effectSeconds{};  // time left of each effect
    float laserCooldown = 0.0f;
    int comboCount = 0;         // bricks broken in quick succession
    float comboSeconds = 0.0f;  // time left to break the next one and keep the combo going

    bool active(Effect effect) const { return effectSeconds[static_cast<int>(effect)] > 0.0f; }
};

}  // namespace btb
