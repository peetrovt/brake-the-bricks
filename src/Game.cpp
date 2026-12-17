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

// In Effect order: the power-up whose icon shows it in the HUD.
constexpr std::array<PowerUpKind, kEffectCount> kEffectIcons = {PowerUpKind::Fireball, PowerUpKind::Laser, PowerUpKind::Slow};

// Extra points for a gold brick, on top of the usual 10.
constexpr int kGoldBonus = 50;

constexpr float kBallLostY = 1040.0f;
constexpr float kBannerCentreY = 800.0f;
constexpr float kPanelY = 12.0f;
constexpr float kPanelWidth = 400.0f;
constexpr float kPanelHeight = 80.0f;

constexpr float kShakeBrick = 4.0f;
constexpr float kShakeGold = 8.0f;
constexpr int kStepsPerTrailParticle = 2;
constexpr float kBannerGrowSeconds = 0.35f;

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

const gfx::Color kMessageColor{1.0f, 0.82f, 0.42f, 1.0f};
const gfx::Color kHudColor{0.99f, 0.87f, 0.58f, 1.0f};
const gfx::Color kWhite{1.0f, 1.0f, 1.0f, 1.0f};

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

Game::Game(const std::string& dataDir, std::string savePath) : art_(dataDir), visuals_(art_), saveFile_(std::move(savePath)) {
    bestScore_ = saveFile_.loadBestScore();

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
    saveFile_.saveBestScore(bestScore_);
    saveFile_.save(state_);
}

bool Game::load() {
    std::optional<GameState> saved = saveFile_.load();
    if (!saved) {
        return false;
    }
    state_ = std::move(*saved);
    bestScore_ = std::max(bestScore_, state_.score);
    newBest_ = state_.score > 0 && state_.score == bestScore_;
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
    newBest_ = false;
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
    message_ = message;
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
    menu_ = menu;
    menuChoice_ = 0;  // so pressing Enter by habit neither quits nor drops the saved game
}

void Game::onMenuKey(int key) {
    switch (key) {
        case GLFW_KEY_ESCAPE:
            playSound(Sound::UiClick);
            if (menu_ == Menu::Start) {
                quitRequested_ = true;  // nothing has been played yet, and the saved game stays
            } else {
                menu_ = Menu::None;
            }
            break;
        case GLFW_KEY_UP:
        case GLFW_KEY_DOWN:
        case GLFW_KEY_LEFT:
        case GLFW_KEY_RIGHT:
        case GLFW_KEY_TAB:
            menuChoice_ = 1 - menuChoice_;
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
    const Menu menu = menu_;
    menu_ = Menu::None;
    if (menu == Menu::Quit) {
        quitRequested_ = menuChoice_ == 1;
    } else if (menuChoice_ == 1) {
        newGame();
    } else if (state_.phase == Phase::Paused) {
        state_.phase = Phase::Playing;  // choosing to continue is enough, without another Enter to unpause
    }
}

void Game::onKeyPress(int key) {
    if (menu_ != Menu::None) {
        onMenuKey(key);
        return;
    }
    if (key == GLFW_KEY_ESCAPE) {
        if (helpVisible_) {
            helpVisible_ = false;
        } else {
            openMenu(Menu::Quit);
        }
        playSound(Sound::UiClick);
        return;
    }
    if (key == GLFW_KEY_H || key == GLFW_KEY_F1) {
        helpVisible_ = !helpVisible_;
        playSound(Sound::UiHover);
        return;
    }
    if (key == GLFW_KEY_M) {
        mixer_.setMuted(!mixer_.muted());
        return;
    }
    if (helpVisible_) {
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
                    newBest_ = false;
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
    if (helpVisible_ || menu_ != Menu::None) {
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
    if (state_.score > bestScore_) {
        bestScore_ = state_.score;
        newBest_ = true;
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
                    bestScore_ = std::max(bestScore_, state_.score);
                    saveFile_.saveBestScore(bestScore_);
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
        bestScore_ = std::max(bestScore_, state_.score);
        saveFile_.saveBestScore(bestScore_);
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
    if (state_.phase == Phase::Ready || state_.phase == Phase::LevelComplete || state_.phase == Phase::GameOver ||
        state_.phase == Phase::Won) {
        drawBanner(message_);
        if ((state_.phase == Phase::GameOver || state_.phase == Phase::Won) && newBest_) {
            // Under the banner, above the paddle.
            const std::string text = "New best score!";
            const float size = 40.0f;
            gfx::Color color = kMessageColor;
            color.a = std::min(visuals_.bannerSeconds() / kBannerGrowSeconds, 1.0f);
            art_.font->draw(text, (kFieldWidth - art_.font->width(text, size)) * 0.5f, 925.0f, size, color);
        }
    } else if (state_.phase != Phase::Playing && !message_.empty()) {
        drawMessage(message_);
    }
    drawHud();
    if (helpVisible_) {
        drawHelp();
    }
    if (menu_ != Menu::None) {
        drawMenu();
    }
}

void Game::drawMenu() const {
    const gfx::Rect panel{660.0f, 330.0f, 600.0f, 420.0f};
    gfx::fillRect({0.0f, 0.0f, kFieldWidth, kFieldHeight}, {0.0f, 0.0f, 0.0f, 0.55f});
    gfx::fillRect(panel, {0.13f, 0.09f, 0.05f, 0.96f});

    auto centred = [&](const std::string& text, float y, float size, const gfx::Color& color) {
        art_.font->draw(text, panel.x + (panel.w - art_.font->width(text, size)) * 0.5f, y, size, color);
    };
    const bool start = menu_ == Menu::Start;
    std::string note;
    if (start) {
        note = "Saved game: level " + std::to_string(state_.levelIndex + 1) + ", score " + std::to_string(state_.score) +
               ", lives " + std::to_string(state_.lives);
    } else if (state_.phase != Phase::GameOver && state_.phase != Phase::Won) {
        note = "Your game will be saved.";
    }
    centred(start ? "Welcome back" : "Quit the game?", panel.y + 40.0f, 60.0f, kMessageColor);
    centred(note, panel.y + 120.0f, 30.0f, {1.0f, 1.0f, 1.0f, 0.6f});

    const char* options[] = {start ? "Continue" : "Resume", start ? "New game" : "Quit"};
    for (int i = 0; i < 2; ++i) {
        const gfx::Rect button{panel.x + 100.0f, panel.y + 190.0f + i * 90.0f, panel.w - 200.0f, 70.0f};
        const bool selected = i == menuChoice_;
        gfx::fillRect(button, selected ? gfx::Color{0.45f, 0.32f, 0.15f, 1.0f} : gfx::Color{1.0f, 1.0f, 1.0f, 0.08f});
        const float size = 42.0f;
        art_.font->draw(options[i], button.x + (button.w - art_.font->width(options[i], size)) * 0.5f,
                    button.y + (button.h - size * 1.15f) * 0.5f, size, selected ? kMessageColor : kWhite);
    }
    centred(std::string("Up / Down - Choose    Enter - Confirm    Esc - ") + (start ? "Quit" : "Back"),
            panel.y + 380.0f, 22.0f, {1.0f, 1.0f, 1.0f, 0.6f});
}

void Game::drawMessage(const std::string& text) const {
    // As big as fits the field, up to the size the font is sharp at.
    const float size = std::min(1600.0f / art_.font->width(text, 1.0f), 90.0f);
    const float x = (kFieldWidth - art_.font->width(text, size)) * 0.5f;
    // Between the lowest brick row of the tallest level and the paddle.
    const float y = 840.0f - 0.5f * size;
    art_.font->draw(text, x, y, size, kMessageColor);
}

void Game::drawBanner(const std::string& text) const {
    const float t = std::min(visuals_.bannerSeconds() / kBannerGrowSeconds, 1.0f);
    const float scale = 0.3f + 0.7f * (1.0f - (1.0f - t) * (1.0f - t) * (1.0f - t));
    const float width = art_.bannerImage->width() * scale;
    const float height = art_.bannerImage->height() * scale;
    gfx::drawImage(*art_.bannerImage, {(kFieldWidth - width) * 0.5f, kBannerCentreY - height * 0.5f, width, height}, t);

    const float size = std::min(780.0f / art_.font->width(text, 1.0f), 90.0f) * scale;
    gfx::Color color = kMessageColor;
    color.a = t;
    // The capitals of this font sit just below the middle of the line.
    art_.font->draw(text, (kFieldWidth - art_.font->width(text, size)) * 0.5f, kBannerCentreY - 0.57f * size, size, color);
}

void Game::drawHud() const {
    const float size = 40.0f;
    const float spacing = 60.0f;
    const float textY = kPanelY + (kPanelHeight - size * 1.15f) * 0.5f;
    const float panelStep = kPanelWidth + 10.0f;

    auto panel = [&](int index) {
        const float x = 20.0f + index * panelStep;
        gfx::drawImage(*art_.panelImage, {x, kPanelY, kPanelWidth, kPanelHeight});
        return x;
    };
    auto centred = [&](float panelX, float width) { return panelX + (kPanelWidth - width) * 0.5f; };

    // The score with the best score in smaller type below it.
    const float scoreSize = 34.0f;
    const float bestSize = 26.0f;
    const float scoreY = kPanelY + (kPanelHeight - (scoreSize + bestSize) * 1.15f) * 0.5f;
    const float scorePanel = panel(0);
    const std::string score = "Score: " + std::to_string(state_.score);
    art_.font->draw(score, centred(scorePanel, art_.font->width(score, scoreSize)), scoreY, scoreSize, kHudColor);
    const std::string best = "Best: " + std::to_string(bestScore_);
    art_.font->draw(best, centred(scorePanel, art_.font->width(best, bestSize)), scoreY + scoreSize * 1.15f, bestSize,
                {kHudColor.r, kHudColor.g, kHudColor.b, 0.7f});

    // Lives can pile up past what fits as a row of icons, so one icon and a count.
    const std::string lives = "x " + std::to_string(state_.lives);
    const float iconGap = 12.0f;
    const float iconSize = static_cast<float>(art_.lifeIcon->width());
    const float livesX = centred(panel(1), iconSize + iconGap + art_.font->width(lives, size));
    gfx::drawImage(*art_.lifeIcon, {livesX, kPanelY + (kPanelHeight - iconSize) * 0.5f, iconSize, iconSize});
    art_.font->draw(lives, livesX + iconSize + iconGap, textY, size, kHudColor);

    const std::string level = "Level " + std::to_string(state_.levelIndex + 1) + "/" + std::to_string(levels().size());
    art_.font->draw(level, centred(panel(2), art_.font->width(level, size)), textY, size, kHudColor);

    const std::string help = "H - Help";
    float right = kFieldWidth - 40.0f - art_.font->width(help, size);
    art_.font->draw(help, right, textY, size, {1.0f, 1.0f, 1.0f, 0.6f});

    // Running effects: an icon with a bar for the time left, right to left before the help hint.
    const float icon = 44.0f;
    const float iconY = 22.0f;
    right -= spacing;
    for (int effect = 0; effect < kEffectCount; ++effect) {
        const float left = state_.effectSeconds[effect];
        if (left <= 0.0f) {
            continue;
        }
        right -= icon;
        gfx::drawImage(*art_.powerUpImages[static_cast<int>(kEffectIcons[effect])], {right, iconY, icon, icon});
        gfx::fillRect({right, iconY + icon + 6.0f, icon, 5.0f}, {1.0f, 1.0f, 1.0f, 0.2f});
        gfx::fillRect({right, iconY + icon + 6.0f, icon * left / kEffectSeconds[effect], 5.0f}, kWhite);
        right -= 16.0f;
    }
}

void Game::drawHelp() const {
    const gfx::Rect panel{360.0f, 110.0f, 1200.0f, 860.0f};
    gfx::fillRect({0.0f, 0.0f, kFieldWidth, kFieldHeight}, {0.0f, 0.0f, 0.0f, 0.55f});
    gfx::fillRect(panel, {0.13f, 0.09f, 0.05f, 0.96f});

    auto centred = [&](const std::string& text, float y, float size, const gfx::Color& color) {
        art_.font->draw(text, panel.x + (panel.w - art_.font->width(text, size)) * 0.5f, y, size, color);
    };
    centred("Brake The Bricks 2.0", panel.y + 30.0f, 66.0f, kMessageColor);
    centred("Left / Right - Move    Enter - Start / Pause", panel.y + 115.0f, 33.0f, kWhite);
    centred("Space - Launch / Fire lasers    M - Sound    F11 - Fullscreen    Esc - Quit", panel.y + 155.0f, 33.0f, kWhite);

    const float icon = 64.0f;
    const float rowHeight = 120.0f;
    for (int kind = 0; kind < kPowerUpKindCount; ++kind) {
        const float x = panel.x + 80.0f + (kind / 4) * 560.0f;
        const float y = panel.y + 240.0f + (kind % 4) * rowHeight;
        gfx::drawImage(*art_.powerUpImages[kind], {x, y, icon, icon});
        const auto powerUp = static_cast<PowerUpKind>(kind);
        art_.font->draw(powerUpName(powerUp), x + icon + 24.0f, y - 8.0f, 44.0f, kMessageColor);
        art_.font->draw(powerUpDescription(powerUp), x + icon + 24.0f, y + 40.0f, 33.0f, kWhite);
    }

    centred("Debug: Q clear level, W/E paddle size, R random power-up, 1-8 drop power-up", panel.y + 787.0f, 22.0f,
            {1.0f, 1.0f, 1.0f, 0.6f});
    centred("H - Close help", panel.y + 817.0f, 22.0f, {1.0f, 1.0f, 1.0f, 0.6f});
}

}  // namespace btb
