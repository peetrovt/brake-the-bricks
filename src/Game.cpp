#include "Game.h"

#include "GameConstants.h"
#include "Level.h"
#include "Random.h"

#include <GLFW/glfw3.h>
#include <algorithm>
#include <cmath>
#include <optional>
#include <utility>

namespace btb {
namespace {

constexpr const char* kStartMessage = "Press Enter to Start!";

// Hitting the ball with the very end of the paddle sends it off at this angle from vertical.
constexpr float kMaxBounceAngle = kPi / 3.0f;
constexpr float kMultiballSpread = 0.4f;  // radians between the split balls
constexpr size_t kMaxBalls = 24;
constexpr float kSlowFactor = 0.65f;

constexpr float kLaserCooldown = 0.2f;

// Keeps a long stall (window dragged, debugger) from replaying seconds of game at once.
constexpr int kMaxStepsPerUpdate = 60;

// Extra points for a gold brick, on top of the usual 10.
constexpr int kGoldBonus = 50;

constexpr float kBallLostY = 1040.0f;

constexpr float kShakeBrick = 4.0f;
constexpr float kShakeGold = 8.0f;
constexpr int kStepsPerTrailParticle = 2;

// brick_hit_flash in atlas.json: how far the brick is nudged on each frame.
constexpr std::array<std::array<float, 2>, 6> kHitShake = {
    {{0.0f, 0.0f}, {3.0f, -1.0f}, {-3.0f, 1.0f}, {2.0f, 0.0f}, {-1.0f, 0.0f}, {0.0f, 0.0f}}};

// In Game::Sound order; files in assets/sounds/.
constexpr std::array<const char*, 24> kSoundFiles = {
    "paddle_hit",     "wall_bounce",    "brick_hit_1",     "brick_hit_2",     "brick_hit_3", "brick_break_1",
    "brick_break_2",  "brick_break_3",  "gold_brick_hit",  "ball_launch",     "powerup_spawn", "powerup_collect",
    "powerdown_curse", "extra_life",    "combo",           "life_lost",       "level_complete", "game_over",
    "ui_click",       "ui_hover",       "ui_pause",        "ui_stone_door",   "ambient_temple_loop",
    "laser_shot",
};
constexpr float kMusicVolume = 0.35f;
// How far left/right sounds at the walls are panned (1 would be fully to one side).
constexpr float kPanWidth = 0.6f;
// A combo: bricks broken, each within kComboSeconds of the last one. Every kComboBricks of them raise the points
// multiplier by one.
constexpr int kComboBricks = 4;
constexpr float kComboSeconds = 0.6f;

// How far a paddle moving at full speed tilts the bounce in its direction, in radians.
constexpr float kPaddleSpinAngle = 0.3f;

// Points the ball up, steeper the closer to the paddle centre it was hit,
// and pushed the way the paddle is moving.
void aimFromPaddle(Ball& ball, float offset, const Player& player) {
    const float t = std::clamp(offset / (player.width() * 0.5f), -1.0f, 1.0f);
    const float spin = std::clamp(player.velocity() / Player::kSpeed, -1.0f, 1.0f) * kPaddleSpinAngle;
    ball.setAngle(std::clamp(t * kMaxBounceAngle + spin, -kMaxBounceAngle, kMaxBounceAngle));
}

void followPaddle(Ball& ball, const Player& player) {
    const float half = player.width() * 0.5f;
    ball.stuckOffset = std::clamp(ball.stuckOffset, -half, half);
    ball.x = std::clamp(player.centerX() + ball.stuckOffset, kWallLeft + Ball::kRadius, kWallRight - Ball::kRadius);
    ball.y = Player::kTop - Ball::kRadius;
}

}  // namespace

Game::Game(const std::string& dataDir, std::string savePath)
    : art_(dataDir), visuals_(art_), hud_(art_), saveFile_(std::move(savePath)) {
    screen_.bestScore = saveFile_.loadBestScore();

    static_assert(kSoundFiles.size() == kSoundCount, "one file per Game::Sound");
    for (int i = 0; i < kSoundCount; ++i) {
        sounds_[i] = mixer_.load(dataDir + "/assets/sounds/" + kSoundFiles[i] + ".ogg");
    }
    mixer_.loop(sounds_[static_cast<int>(Sound::AmbientLoop)], kMusicVolume);

    startLevel();
    showMessage(Phase::Ready, kStartMessage);
    // A saved game still waiting for its first launch has nothing to lose,
    // so it starts without asking.
    if (load() && state_.phase != Phase::Ready) {
        openMenu(Menu::Start);
    }
}

void Game::save() const {
    saveFile_.saveBestScore(screen_.bestScore);
    saveFile_.save(state_);
}

bool Game::load() {
    std::optional<GameState> saved = saveFile_.load();
    if (!saved) {
        return false;
    }
    state_ = std::move(*saved);
    screen_.bestScore = std::max(screen_.bestScore, state_.score);
    screen_.newBest = state_.score > 0 && state_.score == screen_.bestScore;
    rememberPositions();
    visuals_.clearTexts();
    visuals_.clearLevel();
    pendingSeconds_ = 0.0;

    // A game left mid-play comes back paused, so it waits for the player.
    switch (state_.phase) {
        case Phase::Ready:
            showMessage(Phase::Ready, kStartMessage);
            break;
        case Phase::LifeLost:
            showMessage(Phase::LifeLost, "");
            break;
        case Phase::LevelComplete:
            showMessage(Phase::LevelComplete, "Level " + std::to_string(state_.levelIndex + 1));
            break;
        default:
            showMessage(Phase::Paused, "PAUSE");
            break;
    }
    return true;
}

void Game::newGame() {
    state_.levelIndex = 0;
    state_.score = 0;
    screen_.newBest = false;
    state_.lives = kPlayerDefaultLives;
    startLevel();
    showMessage(Phase::Ready, kStartMessage);
}

void Game::startLevel() {
    state_.bricks = buildLevel(state_.levelIndex);
    visuals_.clearLevel();
    resetPaddleAndBall();
    pendingSeconds_ = 0.0;
}

void Game::resetPaddleAndBall() {
    state_.powerUps.clear();
    state_.lasers.clear();
    visuals_.clearTexts();
    state_.effectSeconds.fill(0.0f);
    state_.comboCount = 0;
    state_.comboSeconds = 0.0f;
    state_.player.reset();
    state_.balls.assign(1, Ball{});
    followPaddle(state_.balls.front(), state_.player);
    rememberPositions();
}

void Game::rememberPositions() {
    state_.previousPaddleX = state_.player.centerX();
    for (Ball& ball : state_.balls) {
        ball.previousX = ball.x;
        ball.previousY = ball.y;
    }
}

void Game::showMessage(Phase phase, const std::string& message) {
    state_.phase = phase;
    screen_.message = message;
    visuals_.restartBanner();
}

void Game::playSound(Sound sound, float x, float volume) {
    const float pan = (x - kFieldWidth * 0.5f) / (kFieldWidth * 0.5f) * kPanWidth;
    mixer_.play(sounds_[static_cast<int>(sound)], volume, pan);
}

void Game::playVariant(Sound first, float x, float volume) {
    playSound(static_cast<Sound>(static_cast<int>(first) + randomInt(3)), x, volume);
}

void Game::launch() {
    state_.phase = Phase::Playing;
    if (releaseStuckBalls()) {
        playSound(Sound::BallLaunch, state_.player.centerX());
    }
}

void Game::pause() {
    if (state_.phase != Phase::Playing) {
        return;
    }
    showMessage(Phase::Paused, "PAUSE");
    playSound(Sound::UiPause);
    save();
}

void Game::openMenu(Menu menu) {
    screen_.menu = menu;
    screen_.menuChoice = 0;  // so pressing Enter by habit neither quits nor drops the saved game
}

void Game::onMenuKey(int key) {
    switch (key) {
        case GLFW_KEY_ESCAPE:
            playSound(Sound::UiClick);
            if (screen_.menu == Menu::Start) {
                quitRequested_ = true;  // nothing has been played yet, and the saved game stays
            } else {
                screen_.menu = Menu::None;
            }
            break;
        case GLFW_KEY_UP:
        case GLFW_KEY_DOWN:
        case GLFW_KEY_LEFT:
        case GLFW_KEY_RIGHT:
        case GLFW_KEY_TAB:
            screen_.menuChoice = 1 - screen_.menuChoice;
            playSound(Sound::UiHover);
            break;
        case GLFW_KEY_ENTER:
        case GLFW_KEY_KP_ENTER:
        case GLFW_KEY_SPACE:
            playSound(Sound::UiClick);
            chooseFromMenu();
            break;
    }
}

void Game::chooseFromMenu() {
    const Menu menu = screen_.menu;
    screen_.menu = Menu::None;
    if (menu == Menu::Quit) {
        quitRequested_ = screen_.menuChoice == 1;
    } else if (screen_.menuChoice == 1) {
        newGame();
    } else if (state_.phase == Phase::Paused) {
        state_.phase = Phase::Playing;  // choosing to continue is enough, without another Enter to unpause
    }
}

void Game::onKeyPress(int key) {
    if (screen_.menu != Menu::None) {
        onMenuKey(key);
        return;
    }
    if (key == GLFW_KEY_ESCAPE) {
        if (screen_.helpVisible) {
            screen_.helpVisible = false;
        } else {
            openMenu(Menu::Quit);
        }
        playSound(Sound::UiClick);
        return;
    }
    if (key == GLFW_KEY_H || key == GLFW_KEY_F1) {
        screen_.helpVisible = !screen_.helpVisible;
        playSound(Sound::UiHover);
        return;
    }
    if (key == GLFW_KEY_M) {
        mixer_.setMuted(!mixer_.muted());
        return;
    }
    if (screen_.helpVisible) {
        return;
    }

    switch (key) {
        case GLFW_KEY_ENTER:
        case GLFW_KEY_KP_ENTER:
            switch (state_.phase) {
                case Phase::Ready:
                    playSound(Sound::UiStoneDoor);
                    launch();
                    break;
                case Phase::LifeLost:
                    launch();
                    break;
                case Phase::Paused:
                    state_.phase = Phase::Playing;
                    playSound(Sound::UiPause);
                    break;
                case Phase::Playing:
                    pause();
                    break;
                case Phase::GameOver:
                    // Like the original, a new game continues from the level that was lost.
                    state_.score = 0;
                    screen_.newBest = false;
                    state_.lives = kPlayerDefaultLives;
                    startLevel();
                    playSound(Sound::UiStoneDoor);
                    launch();
                    break;
                case Phase::Won:
                    newGame();
                    playSound(Sound::UiStoneDoor);
                    launch();
                    break;
                case Phase::LevelComplete:
                    startLevel();
                    playSound(Sound::UiStoneDoor);
                    launch();
                    break;
            }
            break;

        case GLFW_KEY_SPACE:
            if (state_.phase == Phase::Ready || state_.phase == Phase::LifeLost) {
                launch();
            } else if (state_.phase == Phase::Playing) {
                fire();
            }
            break;

        // Debug keys.
        case GLFW_KEY_Q:
            state_.bricks.erase(std::remove_if(state_.bricks.begin(), state_.bricks.end(), [](const Brick& b) { return !b.unbreakable(); }),
                          state_.bricks.end());
            break;
        case GLFW_KEY_W:
            state_.player.shrink();
            break;
        case GLFW_KEY_E:
            state_.player.grow();
            break;
        case GLFW_KEY_R:
            state_.powerUps.push_back(PowerUp::makeRandom(state_.player.centerX(), Player::kTop - 400.0f));
            playSound(Sound::PowerUpSpawn, state_.player.centerX());
            break;
        default:
            // 1, 2, 3... drop each power-up kind in turn.
            if (key >= GLFW_KEY_1 && key < GLFW_KEY_1 + kPowerUpKindCount) {
                const int kind = key - GLFW_KEY_1;
                state_.powerUps.push_back(
                    PowerUp::make(state_.player.centerX(), Player::kTop - 400.0f, static_cast<PowerUpKind>(kind)));
                playSound(Sound::PowerUpSpawn, state_.player.centerX());
            }
            break;
    }
}

void Game::update(double seconds, int moveDirection) {
    if (screen_.helpVisible || screen_.menu != Menu::None) {
        return;
    }

    visuals_.update(static_cast<float>(seconds), state_);

    pendingSeconds_ += seconds;
    int steps = 0;
    while (pendingSeconds_ >= kStepSeconds && steps < kMaxStepsPerUpdate) {
        pendingSeconds_ -= kStepSeconds;
        ++steps;
        step(moveDirection);
    }
    if (steps == kMaxStepsPerUpdate) {
        pendingSeconds_ = 0.0;
    }
    if (state_.score > screen_.bestScore) {
        screen_.bestScore = state_.score;
        screen_.newBest = true;
    }
}

void Game::step(int moveDirection) {
    const float seconds = static_cast<float>(kStepSeconds);
    rememberPositions();
    switch (state_.phase) {
        case Phase::Ready:
        case Phase::LifeLost:
            state_.player.move(moveDirection, seconds);
            for (Ball& ball : state_.balls) {
                followPaddle(ball, state_.player);
            }
            break;
        case Phase::Playing:
            state_.player.move(moveDirection, seconds);
            moveBalls(seconds);
            if (state_.balls.empty()) {
                loseLife();
                return;
            }
            moveLasers(seconds);
            movePowerUps(seconds);
            updateEffects(seconds);
            visuals_.updateTexts(seconds);
            if (levelCleared()) {
                playSound(Sound::LevelComplete);
                if (state_.levelIndex < static_cast<int>(levels().size()) - 1) {
                    ++state_.levelIndex;
                    showMessage(Phase::LevelComplete, "Level " + std::to_string(state_.levelIndex + 1));
                } else {
                    showMessage(Phase::Won, "WIN!");
                    screen_.bestScore = std::max(screen_.bestScore, state_.score);
                    saveFile_.saveBestScore(screen_.bestScore);
                }
            }
            break;
        default:
            break;
    }
}

void Game::moveBalls(float seconds) {
    const float distance = ballSpeed() * seconds;
    const Rect paddle = state_.player.rect();
    const float r = Ball::kRadius;
    const bool leaveTrail = ++trailSteps_ % kStepsPerTrailParticle == 0;

    for (auto it = state_.balls.begin(); it != state_.balls.end();) {
        Ball& ball = *it;
        if (ball.stuck) {
            followPaddle(ball, state_.player);
            ++it;
            continue;
        }

        ball.x += ball.dx * distance;
        ball.y += ball.dy * distance;

        if (leaveTrail) {
            visuals_.addTrail(ball.x, ball.y);
        }

        if (ball.x < kWallLeft + r) {
            ball.x = kWallLeft + r;
            ball.dx = std::abs(ball.dx);
            visuals_.spawn(*art_.impactSpark, kWallLeft, ball.y);
            playSound(Sound::WallBounce, kWallLeft);
        } else if (ball.x > kWallRight - r) {
            ball.x = kWallRight - r;
            ball.dx = -std::abs(ball.dx);
            visuals_.spawn(*art_.impactSpark, kWallRight, ball.y);
            playSound(Sound::WallBounce, kWallRight);
        }
        if (ball.y < kCeiling + r) {
            ball.y = kCeiling + r;
            ball.dy = std::abs(ball.dy);
            visuals_.spawn(*art_.impactSpark, ball.x, kCeiling);
            playSound(Sound::WallBounce, ball.x);
        }

        if (ball.dy > 0.0f && paddle.intersectsCircle(ball.x, ball.y, r)) {
            const float offset = ball.x - state_.player.centerX();
            if (ball.y < paddle.y + paddle.h * 0.5f) {
                ball.y = paddle.y - r;
                visuals_.glowPaddle();
                visuals_.spawn(*art_.impactSpark, ball.x, paddle.y);
                playSound(Sound::PaddleHit, ball.x);
                aimFromPaddle(ball, offset, state_.player);
            } else {
                // Caught by the end of the paddle, too low to bounce up: knock it sideways.
                ball.dx = std::copysign(std::abs(ball.dx), offset);
            }
        }

        // A fireball smashes every breakable brick it touches; otherwise the ball bounces off one brick per step.
        for (size_t i = 0; i < state_.bricks.size();) {
            if (!state_.bricks[i].rect().intersectsCircle(ball.x, ball.y, r)) {
                ++i;
                continue;
            }
            if (state_.active(Effect::Fireball) && !state_.bricks[i].unbreakable()) {
                hitBrick(i, true, ball.x, ball.y);
                continue;
            }
            ball.bounceOff(state_.bricks[i].rect());
            hitBrick(i, false, ball.x, ball.y);
            break;
        }

        if (ball.y - r > kFieldHeight) {
            visuals_.spawn(*art_.ballLost, ball.x, kBallLostY);
            it = state_.balls.erase(it);
        } else {
            ++it;
        }
    }
}

bool Game::hitBrick(size_t index, bool smash, float fromX, float fromY) {
    Brick& brick = state_.bricks[index];
    const Rect rect = brick.rect();
    const float hitX = std::clamp(fromX, rect.x, rect.x + rect.w);
    const float hitY = std::clamp(fromY, rect.y, rect.y + rect.h);

    if (brick.unbreakable()) {
        brick.hitSeconds = 0.0f;
        visuals_.spawn(*art_.impactSpark, hitX, hitY);
        playSound(Sound::GoldBrickHit, hitX, 0.7f);  // the metal clang
        return false;
    }
    if (!brick.hit(smash)) {
        state_.score += 5;
        brick.hitSeconds = 0.0f;
        // The dust sprite billows upwards: turn that side away from the brick.
        visuals_.spawn(*art_.impactDust, hitX, hitY, std::atan2(fromY - hitY, fromX - hitX) + kPi * 0.5f);
        playVariant(Sound::BrickHit1, hitX);
        return false;
    }

    const BrickType type = brick.type;
    const float x = brick.centerX();
    const float y = brick.centerY();
    state_.bricks.erase(state_.bricks.begin() + static_cast<std::ptrdiff_t>(index));

    state_.comboCount = state_.comboSeconds > 0.0f ? state_.comboCount + 1 : 1;
    state_.comboSeconds = kComboSeconds;
    const int multiplier = 1 + state_.comboCount / kComboBricks;
    if (state_.comboCount % kComboBricks == 0) {
        playSound(Sound::Combo, x);
        visuals_.showComboText(multiplier, x, y);
    }

    state_.score += (type == BrickType::Gold ? 10 + kGoldBonus : 10) * multiplier;
    visuals_.spawn(*art_.shatterAnimations[static_cast<int>(type)], x, y);
    playVariant(Sound::BrickBreak1, x);
    if (type == BrickType::Gold) {
        visuals_.spawn(*art_.sparkleBurst, x, y, 0.0f, gfx::Blend::Additive);
        playSound(Sound::GoldBrickHit, x);
    }
    visuals_.shakeScreen(type == BrickType::Gold ? kShakeGold : kShakeBrick);
    if (type == BrickType::Jade) {
        state_.powerUps.push_back(PowerUp::makeRandom(x, y));
        playSound(Sound::PowerUpSpawn, x);
    }
    return true;
}

void Game::moveLasers(float seconds) {
    for (auto it = state_.lasers.begin(); it != state_.lasers.end();) {
        it->y -= Laser::kSpeed * seconds;
        const Rect bolt{it->x - Laser::kWidth * 0.5f, it->y, Laser::kWidth, Laser::kHeight};
        bool gone = bolt.y + bolt.h < kCeiling;
        for (size_t i = 0; i < state_.bricks.size() && !gone; ++i) {
            if (bolt.intersects(state_.bricks[i].rect())) {
                const Rect rect = state_.bricks[i].rect();
                hitBrick(i, false, it->x, rect.y + rect.h + 1.0f);  // obsidian bricks just absorb the bolt
                gone = true;
            }
        }
        it = gone ? state_.lasers.erase(it) : it + 1;
    }
}

void Game::movePowerUps(float seconds) {
    const Rect paddle = state_.player.rect();
    for (size_t i = 0; i < state_.powerUps.size();) {
        PowerUp& powerUp = state_.powerUps[i];
        powerUp.y += powerUp.speed * seconds;
        if (paddle.intersectsCircle(powerUp.x, powerUp.y, PowerUp::kRadius)) {
            const PowerUp caught = powerUp;
            state_.powerUps.erase(state_.powerUps.begin() + static_cast<std::ptrdiff_t>(i));
            applyPowerUp(caught);
        } else if (powerUp.y - PowerUp::kRadius > kFieldHeight) {
            state_.powerUps.erase(state_.powerUps.begin() + static_cast<std::ptrdiff_t>(i));
        } else {
            ++i;
        }
    }
}

void Game::updateEffects(float seconds) {
    for (int effect = 0; effect < kEffectCount; ++effect) {
        state_.effectSeconds[effect] = std::max(0.0f, state_.effectSeconds[effect] - seconds);
    }
    state_.laserCooldown = std::max(0.0f, state_.laserCooldown - seconds);
    state_.comboSeconds = std::max(0.0f, state_.comboSeconds - seconds);
}

void Game::applyPowerUp(const PowerUp& powerUp) {
    state_.score += 10;
    visuals_.showPowerUpText(powerUpName(powerUp.kind), powerUp.x);
    switch (powerUp.kind) {
        case PowerUpKind::ExtraLife:
            playSound(Sound::ExtraLife, powerUp.x);
            break;
        case PowerUpKind::Shrink:
            playSound(Sound::PowerDownCurse, powerUp.x);
            break;
        default:
            playSound(Sound::PowerUpCollect, powerUp.x);
            break;
    }

    switch (powerUp.kind) {
        case PowerUpKind::ExtraLife:
            ++state_.lives;
            break;
        case PowerUpKind::Multiball: {
            std::vector<Ball> added;
            for (const Ball& ball : state_.balls) {
                for (float angle : {-kMultiballSpread, kMultiballSpread}) {
                    if (state_.balls.size() + added.size() >= kMaxBalls) {
                        break;
                    }
                    Ball copy = ball;
                    copy.rotate(angle);
                    added.push_back(copy);
                }
            }
            state_.balls.insert(state_.balls.end(), added.begin(), added.end());
            break;
        }
        case PowerUpKind::Expand:
            state_.player.grow();
            break;
        case PowerUpKind::Shrink:
            state_.player.shrink();
            break;
        case PowerUpKind::Laser:
            state_.effectSeconds[static_cast<int>(Effect::Laser)] = kEffectSeconds[static_cast<int>(Effect::Laser)];
            break;
        case PowerUpKind::Fireball:
            state_.effectSeconds[static_cast<int>(Effect::Fireball)] = kEffectSeconds[static_cast<int>(Effect::Fireball)];
            break;
        case PowerUpKind::Slow:
            state_.effectSeconds[static_cast<int>(Effect::Slow)] = kEffectSeconds[static_cast<int>(Effect::Slow)];
            break;
        case PowerUpKind::Bonus:
            state_.score += 500;
            break;
    }
}

void Game::fire() {
    if (state_.active(Effect::Laser) && state_.laserCooldown <= 0.0f) {
        state_.lasers.push_back({state_.player.centerX(), Player::kTop - Laser::kHeight});
        state_.laserCooldown = kLaserCooldown;
        playSound(Sound::LaserShot, state_.player.centerX());
    }
}

bool Game::releaseStuckBalls() {
    bool released = false;
    for (Ball& ball : state_.balls) {
        if (!ball.stuck) {
            continue;
        }
        ball.stuck = false;
        released = true;
        aimFromPaddle(ball, ball.stuckOffset, state_.player);
        // Straight up would just bounce between the paddle and the ceiling.
        if (std::abs(ball.dx) < 0.17f) {
            ball.setAngle((randomInt(2) == 0 ? -1.0f : 1.0f) * randomFloat(0.26f, 0.52f));
        }
    }
    return released;
}

void Game::loseLife() {
    if (--state_.lives > 0) {
        resetPaddleAndBall();
        showMessage(Phase::LifeLost, "");
        playSound(Sound::LifeLost);
    } else {
        showMessage(Phase::GameOver, "GAME OVER");
        playSound(Sound::GameOver);
        screen_.bestScore = std::max(screen_.bestScore, state_.score);
        saveFile_.saveBestScore(screen_.bestScore);
    }
}

float Game::ballSpeed() const {
    const float speed = levels()[state_.levelIndex].ballSpeed;
    return state_.active(Effect::Slow) ? speed * kSlowFactor : speed;
}

bool Game::levelCleared() const {
    return std::all_of(state_.bricks.begin(), state_.bricks.end(), [](const Brick& b) { return b.unbreakable(); });
}

void Game::drawTorches() const {
    for (size_t i = 0; i < kTorchX.size(); ++i) {
        // Between 0.8 and 1.0; the two torches flicker out of step.
        const float flicker = 0.9f + 0.06f * std::sin(visuals_.clock() * 11.0f + i * 2.0f) + 0.04f * std::sin(visuals_.clock() * 23.0f + i);
        const float half = art_.torchGlow->width() * 0.5f;
        gfx::drawImage(*art_.torchGlow, {kTorchX[i] - half, kTorchY - half, 2.0f * half, 2.0f * half}, flicker,
                       gfx::Blend::Additive);
        art_.torchFlame->draw(visuals_.clock() + i * 0.31f, kTorchX[i], kTorchY);
    }
}

void Game::drawBrick(const Brick& brick) const {
    const bool animating = brick.hitSeconds >= 0.0f;
    if (animating && brick.unbreakable()) {
        art_.obsidianClang->draw(brick.hitSeconds, brick.centerX(), brick.centerY());
        return;
    }
    float dx = 0.0f;
    float dy = 0.0f;
    if (animating) {
        const auto& nudge = kHitShake[art_.hitFlash->frameAt(brick.hitSeconds)];
        dx = nudge[0];
        dy = nudge[1];
    }
    const gfx::Texture& image = *art_.brickImages[static_cast<int>(brick.type)][brick.variant][brick.cracks()];
    gfx::drawImage(image, {brick.x + dx, brick.y + dy, Brick::kWidth, Brick::kHeight});
    if (animating) {
        art_.hitFlash->draw(brick.hitSeconds, brick.centerX() + dx, brick.centerY() + dy, 0.0f, gfx::Blend::Additive);
    }
}

void Game::drawBall(const Ball& ball) const {
    const float t = static_cast<float>(pendingSeconds_ / kStepSeconds);
    const float x = ball.previousX + (ball.x - ball.previousX) * t;
    const float y = ball.previousY + (ball.y - ball.previousY) * t;
    art_.ballGlowPulse->draw(visuals_.clock(), x, y, 0.0f, gfx::Blend::Additive);
    if (state_.active(Effect::Fireball)) {
        // The flame points up in the sprite; this turns it to trail behind the ball.
        art_.ballFire->draw(visuals_.clock(), x, y, std::atan2(ball.dy, ball.dx) - kPi * 0.5f);
    } else {
        gfx::drawImage(*art_.ballImage, {x - Ball::kRadius, y - Ball::kRadius, 2.0f * Ball::kRadius, 2.0f * Ball::kRadius});
    }
}

void Game::draw() const {
    // Under the shaken copy, so the edges it uncovers show the wall rather than black.
    gfx::drawImage(*art_.background, {0.0f, 0.0f, kFieldWidth, kFieldHeight});
    gfx::setOffset(visuals_.shakeX(), visuals_.shakeY());
    gfx::drawImage(*art_.background, {0.0f, 0.0f, kFieldWidth, kFieldHeight});

    drawTorches();
    visuals_.drawRoomParticles();

    for (const Brick& brick : state_.bricks) {
        drawBrick(brick);
    }

    // Frames fall between game steps, so moving things are drawn part way from the last step to this one.
    // Otherwise a frame would show a whole step more or less than its neighbours, which looks like stutter.
    const float t = static_cast<float>(pendingSeconds_ / kStepSeconds);
    // How long ago lasers and power-ups, which move in straight lines, were where they are drawn.
    const float behind = state_.phase == Phase::Playing ? (1.0f - t) * static_cast<float>(kStepSeconds) : 0.0f;

    for (const Laser& laser : state_.lasers) {
        art_.laserShot->draw(visuals_.clock(), laser.x, laser.y + Laser::kSpeed * behind + Laser::kHeight * 0.5f, 0.0f, gfx::Blend::Additive);
    }
    for (const PowerUp& powerUp : state_.powerUps) {
        art_.powerUpAnimations[static_cast<int>(powerUp.kind)]->draw(visuals_.clock(), powerUp.x,
                                                                   powerUp.y - powerUp.speed * behind);
    }

    const int paddleSize = static_cast<int>(state_.player.size());
    Rect paddle = state_.player.rect();
    const float paddleX = state_.previousPaddleX + (state_.player.centerX() - state_.previousPaddleX) * t;
    paddle.x = paddleX - paddle.w * 0.5f;
    if (visuals_.paddleGlowSeconds() >= 0.0f) {
        art_.paddleGlow[paddleSize]->draw(visuals_.paddleGlowSeconds(), paddleX, paddle.y + paddle.h * 0.5f);
    } else {
        gfx::drawImage(*art_.paddleImages[paddleSize], {paddle.x, paddle.y, paddle.w, paddle.h});
    }

    visuals_.drawTrail();
    for (const Ball& ball : state_.balls) {
        drawBall(ball);
    }
    visuals_.drawOneShots();

    gfx::setOffset(0.0f, 0.0f);

    visuals_.drawTexts();
    hud_.draw(state_, screen_, visuals_.bannerSeconds());
}

}  // namespace btb
