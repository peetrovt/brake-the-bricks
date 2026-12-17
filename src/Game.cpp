#include "Game.h"

#include "GameConstants.h"
#include "Level.h"
#include "Random.h"

#include <GLFW/glfw3.h>
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <limits>
#include <utility>

namespace btb {
namespace {

constexpr const char* kStartMessage = "Press Enter to Start!";
constexpr const char* kSaveHeader = "brake-the-bricks-save";
constexpr const char* kBestScoreFile = "best.txt";
constexpr int kSaveVersion = 1;

constexpr float kPi = 3.14159265358979f;
// Hitting the ball with the very end of the paddle sends it off at this angle from vertical.
constexpr float kMaxBounceAngle = kPi / 3.0f;
constexpr float kMultiballSpread = 0.4f;  // radians between the split balls
constexpr size_t kMaxBalls = 24;
constexpr float kSlowFactor = 0.65f;

constexpr float kLaserCooldown = 0.2f;

constexpr float kFloatingTextSeconds = 1.2f;

// Keeps a long stall (window dragged, debugger) from replaying seconds of game at once.
constexpr int kMaxStepsPerUpdate = 60;

// In Effect order: the power-up whose icon shows it in the HUD.
constexpr std::array<PowerUpKind, kEffectCount> kEffectIcons = {PowerUpKind::Fireball, PowerUpKind::Laser, PowerUpKind::Slow};

// Extra points for a gold brick, on top of the usual 10.
constexpr int kGoldBonus = 50;

constexpr float kTorchY = 560.0f;
constexpr std::array<float, 2> kTorchX = {50.0f, 1870.0f};
constexpr float kBallLostY = 1040.0f;
constexpr float kBannerCentreY = 800.0f;
constexpr float kPanelY = 12.0f;
constexpr float kPanelWidth = 400.0f;
constexpr float kPanelHeight = 80.0f;

constexpr float kShakeSeconds = 0.18f;
constexpr float kShakeBrick = 4.0f;
constexpr float kShakeGold = 8.0f;
constexpr int kDustMoteCount = 60;
constexpr float kEmberInterval = 0.08f;
constexpr int kStepsPerTrailParticle = 2;
constexpr float kBannerGrowSeconds = 0.35f;
constexpr float kSparkleInterval = 0.15f;
constexpr float kSparkleSeconds = 3.0f;  // how long a cleared level keeps sparkling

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

const char* brickTypeName(int type) {
    static const std::array<const char*, kBrickTypeCount> names = {"sandstone", "limestone", "granite",
                                                                   "jade",      "gold",      "obsidian"};
    return names[type];
}

// In PowerUpKind order; names the files in powerups/ and anim/.
const char* powerUpFile(int kind) {
    static const std::array<const char*, kPowerUpKindCount> names = {
        "life", "multiball", "expand", "shrink", "laser", "fireball", "slow", "bonus",
    };
    return names[kind];
}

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

Game::Game(const std::string& dataDir, std::string savePath) : savePath_(std::move(savePath)) {
    if (!savePath_.empty()) {
        bestScorePath_ = (std::filesystem::path(savePath_).parent_path() / kBestScoreFile).string();
    }
    loadBestScore();
    const std::string art = dataDir + "/assets/";
    auto load = [&](const std::string& name) { return std::make_unique<gfx::Texture>(art + name); };
    auto strip = [&](const std::string& name, const AnimationInfo& info) {
        return std::make_unique<Animation>(art + "anim/" + name + ".png", info);
    };

    font_ = std::make_unique<gfx::Font>(dataDir + "/assets/fonts/LiberationSans-Bold.ttf");

    background_ = load("background/background.png");
    torchGlow_ = load("background/torch_glow.png");
    dustMoteImage_ = load("background/dust_mote.png");
    emberImage_ = load("background/ember.png");
    paddleImages_[static_cast<int>(PaddleSize::Short)] = load("paddle/paddle_short.png");
    paddleImages_[static_cast<int>(PaddleSize::Normal)] = load("paddle/paddle_normal.png");
    paddleImages_[static_cast<int>(PaddleSize::Wide)] = load("paddle/paddle_long.png");
    ballImage_ = load("ball/ball.png");
    trailImage_ = load("ball/trail_particle.png");
    panelImage_ = load("ui/panel.png");
    bannerImage_ = load("ui/banner.png");
    lifeIcon_ = load("ui/life_icon.png");

    for (int type = 0; type < kBrickTypeCount; ++type) {
        const auto brickType = static_cast<BrickType>(type);
        for (int variant = 0; variant < brickVariants(brickType); ++variant) {
            const std::string base = std::string("bricks/") + brickTypeName(type) + "_" + static_cast<char>('a' + variant);
            brickImages_[type][variant][0] = load(base + ".png");
            for (int cracks = 1; cracks < brickMaxHits(brickType); ++cracks) {
                brickImages_[type][variant][cracks] = load(base + "_crack" + std::to_string(cracks) + ".png");
            }
        }
        if (brickType != BrickType::Obsidian) {
            shatterAnimations_[type] =
                strip(std::string("brick_shatter_") + brickTypeName(type), {320, 256, 18, 30.0f, false, 160.0f, 112.0f});
        }
    }
    for (int kind = 0; kind < kPowerUpKindCount; ++kind) {
        const std::string name = std::string("powerup_") + powerUpFile(kind);
        powerUpImages_[kind] = load("powerups/" + name + ".png");
        powerUpAnimations_[kind] = strip(name, {64, 64, 12, 15.0f, true, 32.0f, 32.0f});
    }

    hitFlash_ = strip("brick_hit_flash", {128, 48, 6, 30.0f, false, 64.0f, 24.0f});
    obsidianClang_ = strip("brick_clang_obsidian", {128, 48, 8, 30.0f, false, 64.0f, 24.0f});
    impactDust_ = strip("impact_dust", {96, 96, 8, 24.0f, false, 48.0f, 67.0f});
    impactSpark_ = strip("impact_spark", {64, 64, 8, 30.0f, false, 32.0f, 32.0f});
    paddleGlow_[static_cast<int>(PaddleSize::Short)] = strip("paddle_glow_short", {176, 48, 8, 24.0f, false, 88.0f, 24.0f});
    paddleGlow_[static_cast<int>(PaddleSize::Normal)] = strip("paddle_glow_normal", {256, 48, 8, 24.0f, false, 128.0f, 24.0f});
    paddleGlow_[static_cast<int>(PaddleSize::Wide)] = strip("paddle_glow_long", {352, 48, 8, 24.0f, false, 176.0f, 24.0f});
    torchFlame_ = strip("torch_flame", {64, 128, 8, 12.0f, true, 32.0f, 118.0f});
    ballFire_ = strip("ball_fire", {96, 96, 8, 15.0f, true, 48.0f, 61.0f});
    ballGlowPulse_ = strip("ball_glow_pulse", {96, 96, 8, 12.0f, true, 48.0f, 48.0f});
    ballLost_ = strip("ball_lost", {128, 128, 14, 30.0f, false, 64.0f, 40.0f});
    sparkleBurst_ = strip("sparkle_burst", {256, 256, 16, 24.0f, false, 128.0f, 128.0f});
    laserShot_ = strip("laser_shot", {16, 64, 4, 20.0f, true, 8.0f, 32.0f});

    for (int i = 0; i < kDustMoteCount; ++i) {
        // Part way through their lives, so the room is not empty at the start.
        dustMotes_.push_back(makeDustMote(randomFloat(0.0f, 4.0f)));
    }

    static_assert(kSoundFiles.size() == kSoundCount, "one file per Game::Sound");
    for (int i = 0; i < kSoundCount; ++i) {
        sounds_[i] = mixer_.load(dataDir + "/assets/sounds/" + kSoundFiles[i] + ".ogg");
    }
    mixer_.loop(sounds_[static_cast<int>(Sound::AmbientLoop)], kMusicVolume);

    startLevel();
    showMessage(Phase::Ready, kStartMessage);
    // The member, not the image loader above. A saved game still waiting for its first launch has nothing to lose,
    // so it starts without asking.
    if (this->load() && state_.phase != Phase::Ready) {
        openMenu(Menu::Start);
    }
}

// The save file is plain text: a header line, then one line per value or object.
// Only what the rules depend on is kept; animations and particles start afresh.
void Game::save() const {
    if (savePath_.empty()) {
        return;
    }
    saveBestScore();
    std::error_code error;
    if (state_.phase == Phase::GameOver || state_.phase == Phase::Won) {
        std::filesystem::remove(savePath_, error);
        return;
    }

    const std::filesystem::path path(savePath_);
    std::filesystem::create_directories(path.parent_path(), error);
    // Written next to the save and renamed over it, so a crash mid-write cannot leave half a file.
    const std::filesystem::path temporary = path.string() + ".tmp";
    {
        std::ofstream out(temporary);
        out.precision(std::numeric_limits<float>::max_digits10);
        out << kSaveHeader << ' ' << kSaveVersion << '\n';
        out << "state " << static_cast<int>(state_.phase) << '\n';
        out << "level " << state_.levelIndex << '\n';
        out << "lives " << state_.lives << '\n';
        out << "score " << state_.score << '\n';
        out << "paddle " << state_.player.centerX() << ' ' << static_cast<int>(state_.player.size()) << '\n';
        out << "effects";
        for (float seconds : state_.effectSeconds) {
            out << ' ' << seconds;
        }
        out << '\n';
        out << "laser_cooldown " << state_.laserCooldown << '\n';
        out << "combo " << state_.comboCount << ' ' << state_.comboSeconds << '\n';
        out << "balls " << state_.balls.size() << '\n';
        for (const Ball& ball : state_.balls) {
            out << ball.x << ' ' << ball.y << ' ' << ball.dx << ' ' << ball.dy << ' ' << ball.stuck << ' '
                << ball.stuckOffset << '\n';
        }
        out << "bricks " << state_.bricks.size() << '\n';
        for (const Brick& brick : state_.bricks) {
            out << brick.x << ' ' << brick.y << ' ' << static_cast<int>(brick.type) << ' ' << brick.variant << ' '
                << brick.hitsLeft << '\n';
        }
        out << "powerups " << state_.powerUps.size() << '\n';
        for (const PowerUp& powerUp : state_.powerUps) {
            out << powerUp.x << ' ' << powerUp.y << ' ' << powerUp.speed << ' ' << static_cast<int>(powerUp.kind)
                << '\n';
        }
        out << "lasers " << state_.lasers.size() << '\n';
        for (const Laser& laser : state_.lasers) {
            out << laser.x << ' ' << laser.y << '\n';
        }
        if (!out.flush()) {
            out.close();
            std::filesystem::remove(temporary, error);
            return;
        }
    }
    std::filesystem::rename(temporary, path, error);
}

bool Game::load() {
    if (savePath_.empty()) {
        return false;
    }
    std::ifstream in(savePath_);
    if (!in) {
        return false;
    }

    // Each line starts with a name; a different one than expected fails the stream.
    auto expect = [&in](const char* name) {
        std::string word;
        if (in >> word && word != name) {
            in.setstate(std::ios::failbit);
        }
        return static_cast<bool>(in);
    };
    auto count = [&](const char* name) {
        size_t n = 0;
        if (expect(name) && !(in >> n && n <= 10000)) {
            in.setstate(std::ios::failbit);
        }
        return in ? n : 0;
    };

    int version = 0;
    if (!(expect(kSaveHeader) && in >> version) || version != kSaveVersion) {
        return false;
    }
    int state = 0;
    int level = 0;
    int lives = 0;
    int score = 0;
    float paddleX = 0.0f;
    int paddleSize = 0;
    std::array<float, kEffectCount> effects{};
    float laserCooldown = 0.0f;
    int combo = 0;
    float comboSeconds = 0.0f;
    expect("state") && in >> state;
    expect("level") && in >> level;
    expect("lives") && in >> lives;
    expect("score") && in >> score;
    expect("paddle") && in >> paddleX >> paddleSize;
    if (expect("effects")) {
        for (float& seconds : effects) {
            in >> seconds;
        }
    }
    expect("laser_cooldown") && in >> laserCooldown;
    expect("combo") && in >> combo >> comboSeconds;

    std::vector<Ball> balls(count("balls"));
    for (Ball& ball : balls) {
        in >> ball.x >> ball.y >> ball.dx >> ball.dy >> ball.stuck >> ball.stuckOffset;
    }
    std::vector<Brick> bricks(count("bricks"));
    for (Brick& brick : bricks) {
        int type = 0;
        in >> brick.x >> brick.y >> type >> brick.variant >> brick.hitsLeft;
        if (!in || type < 0 || type >= kBrickTypeCount) {
            in.setstate(std::ios::failbit);
            break;
        }
        brick.type = static_cast<BrickType>(type);
        brick.hitSeconds = -1.0f;
        if (brick.variant < 0 || brick.variant >= brickVariants(brick.type) || brick.hitsLeft < 1 ||
            brick.hitsLeft > brickMaxHits(brick.type)) {
            in.setstate(std::ios::failbit);
            break;
        }
    }
    std::vector<PowerUp> powerUps(count("powerups"));
    for (PowerUp& powerUp : powerUps) {
        int kind = 0;
        in >> powerUp.x >> powerUp.y >> powerUp.speed >> kind;
        if (!in || kind < 0 || kind >= kPowerUpKindCount) {
            in.setstate(std::ios::failbit);
            break;
        }
        powerUp.kind = static_cast<PowerUpKind>(kind);
    }
    std::vector<Laser> lasers(count("lasers"));
    for (Laser& laser : lasers) {
        in >> laser.x >> laser.y;
    }

    const auto restored = static_cast<Phase>(state);
    const bool resumable = restored == Phase::Ready || restored == Phase::Playing || restored == Phase::Paused ||
                           restored == Phase::LifeLost || restored == Phase::LevelComplete;
    if (!in || !resumable || level < 0 || level >= static_cast<int>(levels().size()) || lives < 1 || combo < 0 ||
        paddleSize < 0 || paddleSize > static_cast<int>(PaddleSize::Wide) ||
        (balls.empty() && restored != Phase::LevelComplete)) {
        return false;
    }

    state_.levelIndex = level;
    state_.lives = lives;
    state_.score = score;
    bestScore_ = std::max(bestScore_, state_.score);
    newBest_ = state_.score > 0 && state_.score == bestScore_;
    state_.player.restore(paddleX, static_cast<PaddleSize>(paddleSize));
    state_.effectSeconds = effects;
    state_.laserCooldown = laserCooldown;
    state_.comboCount = combo;
    state_.comboSeconds = comboSeconds;
    state_.balls = std::move(balls);
    state_.bricks = std::move(bricks);
    state_.powerUps = std::move(powerUps);
    state_.lasers = std::move(lasers);
    rememberPositions();
    floatingTexts_.clear();
    oneShots_.clear();
    trail_.clear();
    paddleGlowSeconds_ = -1.0f;
    pendingSeconds_ = 0.0;

    // A game left mid-play comes back paused, so it waits for the player.
    switch (restored) {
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

// The best score file holds just the number.
void Game::loadBestScore() {
    if (bestScorePath_.empty()) {
        return;
    }
    std::ifstream in(bestScorePath_);
    int best = 0;
    if (in >> best && best > 0) {
        bestScore_ = best;
    }
}

void Game::saveBestScore() const {
    if (bestScorePath_.empty() || bestScore_ <= 0) {
        return;
    }
    const std::filesystem::path path(bestScorePath_);
    std::error_code error;
    std::filesystem::create_directories(path.parent_path(), error);
    // Written next to the file and renamed over it, like the save.
    const std::filesystem::path temporary = path.string() + ".tmp";
    {
        std::ofstream out(temporary);
        out << bestScore_ << '\n';
        if (!out.flush()) {
            out.close();
            std::filesystem::remove(temporary, error);
            return;
        }
    }
    std::filesystem::rename(temporary, path, error);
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
    oneShots_.clear();
    trail_.clear();
    paddleGlowSeconds_ = -1.0f;
    resetPaddleAndBall();
    pendingSeconds_ = 0.0;
}

void Game::resetPaddleAndBall() {
    state_.powerUps.clear();
    state_.lasers.clear();
    floatingTexts_.clear();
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
    bannerSeconds_ = 0.0f;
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

    updateVisuals(static_cast<float>(seconds));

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
            for (auto it = floatingTexts_.begin(); it != floatingTexts_.end();) {
                it->age += seconds;
                it->y -= 60.0f * seconds;
                it = it->age > kFloatingTextSeconds ? floatingTexts_.erase(it) : it + 1;
            }
            if (levelCleared()) {
                playSound(Sound::LevelComplete);
                if (state_.levelIndex < static_cast<int>(levels().size()) - 1) {
                    ++state_.levelIndex;
                    showMessage(Phase::LevelComplete, "Level " + std::to_string(state_.levelIndex + 1));
                } else {
                    showMessage(Phase::Won, "WIN!");
                    bestScore_ = std::max(bestScore_, state_.score);
                    saveBestScore();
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
            trail_.push_back({trailImage_.get(), ball.x, ball.y, 0.0f, 0.0f, 0.22f, 0.7f, gfx::Blend::Additive, false, 0.0f});
        }

        if (ball.x < kWallLeft + r) {
            ball.x = kWallLeft + r;
            ball.dx = std::abs(ball.dx);
            spawn(*impactSpark_, kWallLeft, ball.y);
            playSound(Sound::WallBounce, kWallLeft);
        } else if (ball.x > kWallRight - r) {
            ball.x = kWallRight - r;
            ball.dx = -std::abs(ball.dx);
            spawn(*impactSpark_, kWallRight, ball.y);
            playSound(Sound::WallBounce, kWallRight);
        }
        if (ball.y < kCeiling + r) {
            ball.y = kCeiling + r;
            ball.dy = std::abs(ball.dy);
            spawn(*impactSpark_, ball.x, kCeiling);
            playSound(Sound::WallBounce, ball.x);
        }

        if (ball.dy > 0.0f && paddle.intersectsCircle(ball.x, ball.y, r)) {
            const float offset = ball.x - state_.player.centerX();
            if (ball.y < paddle.y + paddle.h * 0.5f) {
                ball.y = paddle.y - r;
                paddleGlowSeconds_ = 0.0f;
                spawn(*impactSpark_, ball.x, paddle.y);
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
            spawn(*ballLost_, ball.x, kBallLostY);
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
        spawn(*impactSpark_, hitX, hitY);
        playSound(Sound::GoldBrickHit, hitX, 0.7f);  // the metal clang
        return false;
    }
    if (!brick.hit(smash)) {
        state_.score += 5;
        brick.hitSeconds = 0.0f;
        // The dust sprite billows upwards: turn that side away from the brick.
        spawn(*impactDust_, hitX, hitY, std::atan2(fromY - hitY, fromX - hitX) + kPi * 0.5f);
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
        // Only the latest multiplier is shown: fast combos would pile their labels on top of each other.
        floatingTexts_.erase(std::remove_if(floatingTexts_.begin(), floatingTexts_.end(),
                                            [](const FloatingText& text) { return text.combo; }),
                             floatingTexts_.end());
        floatingTexts_.push_back({"COMBO \xD7" + std::to_string(multiplier), x, y, 0.0f, true});
    }

    state_.score += (type == BrickType::Gold ? 10 + kGoldBonus : 10) * multiplier;
    spawn(*shatterAnimations_[static_cast<int>(type)], x, y);
    playVariant(Sound::BrickBreak1, x);
    if (type == BrickType::Gold) {
        spawn(*sparkleBurst_, x, y, 0.0f, gfx::Blend::Additive);
        playSound(Sound::GoldBrickHit, x);
    }
    shakeScreen(type == BrickType::Gold ? kShakeGold : kShakeBrick);
    if (type == BrickType::Jade) {
        state_.powerUps.push_back(PowerUp::makeRandom(x, y));
        playSound(Sound::PowerUpSpawn, x);
    }
    return true;
}

void Game::spawn(const Animation& animation, float x, float y, float rotation, gfx::Blend blend) {
    oneShots_.push_back({&animation, x, y, rotation, blend, 0.0f});
}

void Game::shakeScreen(float pixels) {
    // A weaker hit must not cut a stronger shake short.
    if (shakeSeconds_ <= 0.0f || pixels >= shakePixels_) {
        shakePixels_ = pixels;
        shakeSeconds_ = kShakeSeconds;
    }
}

Game::Particle Game::makeDustMote(float age) const {
    return {dustMoteImage_.get(),
            randomFloat(kWallLeft, kWallRight),
            randomFloat(kCeiling, kFieldHeight),
            randomFloat(-14.0f, 14.0f),
            randomFloat(-18.0f, 6.0f),
            randomFloat(5.0f, 10.0f),
            0.4f,
            gfx::Blend::Normal,
            true,
            age};
}

void Game::updateVisuals(float seconds) {
    clock_ += seconds;

    for (OneShot& shot : oneShots_) {
        shot.age += seconds;
    }
    oneShots_.erase(std::remove_if(oneShots_.begin(), oneShots_.end(),
                                   [](const OneShot& shot) { return shot.animation->finished(shot.age); }),
                    oneShots_.end());

    for (Brick& brick : state_.bricks) {
        if (brick.hitSeconds >= 0.0f) {
            brick.hitSeconds += seconds;
            if ((brick.unbreakable() ? obsidianClang_ : hitFlash_)->finished(brick.hitSeconds)) {
                brick.hitSeconds = -1.0f;
            }
        }
    }
    if (paddleGlowSeconds_ >= 0.0f) {
        paddleGlowSeconds_ += seconds;
        if (paddleGlow_[static_cast<int>(state_.player.size())]->finished(paddleGlowSeconds_)) {
            paddleGlowSeconds_ = -1.0f;
        }
    }

    auto advance = [seconds](std::vector<Particle>& particles) {
        for (Particle& p : particles) {
            p.age += seconds;
            p.x += p.vx * seconds;
            p.y += p.vy * seconds;
        }
    };
    auto removeDead = [](std::vector<Particle>& particles) {
        particles.erase(std::remove_if(particles.begin(), particles.end(),
                                       [](const Particle& p) { return p.age >= p.life; }),
                        particles.end());
    };
    advance(dustMotes_);
    advance(embers_);
    advance(trail_);
    removeDead(embers_);
    removeDead(trail_);
    for (Particle& mote : dustMotes_) {
        if (mote.age >= mote.life) {
            mote = makeDustMote(0.0f);
        }
    }

    emberTimer_ -= seconds;
    if (emberTimer_ <= 0.0f) {
        emberTimer_ = kEmberInterval;
        const float x = kTorchX[randomInt(static_cast<int>(kTorchX.size()))];
        embers_.push_back({emberImage_.get(), x + randomFloat(-12.0f, 12.0f), kTorchY - randomFloat(30.0f, 80.0f),
                           randomFloat(-25.0f, 25.0f), randomFloat(-150.0f, -60.0f), randomFloat(0.7f, 1.5f), 1.0f,
                           gfx::Blend::Additive, false, 0.0f});
    }

    bannerSeconds_ += seconds;
    sparkleTimer_ -= seconds;
    if ((state_.phase == Phase::LevelComplete || state_.phase == Phase::Won) && bannerSeconds_ < kSparkleSeconds &&
        sparkleTimer_ <= 0.0f) {
        sparkleTimer_ = kSparkleInterval;
        spawn(*sparkleBurst_, randomFloat(kWallLeft + 128.0f, kWallRight - 128.0f), randomFloat(kCeiling + 128.0f, 900.0f),
              0.0f, gfx::Blend::Additive);
    }

    shakeSeconds_ = std::max(0.0f, shakeSeconds_ - seconds);
    const float shake = shakePixels_ * shakeSeconds_ / kShakeSeconds;
    shakeX_ = shakeSeconds_ > 0.0f ? randomFloat(-shake, shake) : 0.0f;
    shakeY_ = shakeSeconds_ > 0.0f ? randomFloat(-shake, shake) : 0.0f;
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
    // Labels of power-ups caught close together stack upwards instead of overlapping.
    const auto recent = std::count_if(floatingTexts_.begin(), floatingTexts_.end(),
                                      [](const FloatingText& text) { return !text.combo && text.age < 0.4f; });
    floatingTexts_.push_back({powerUpName(powerUp.kind), powerUp.x, Player::kTop - 60.0f - 40.0f * recent, 0.0f,
                              false});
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
        saveBestScore();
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
        const float flicker = 0.9f + 0.06f * std::sin(clock_ * 11.0f + i * 2.0f) + 0.04f * std::sin(clock_ * 23.0f + i);
        const float half = torchGlow_->width() * 0.5f;
        gfx::drawImage(*torchGlow_, {kTorchX[i] - half, kTorchY - half, 2.0f * half, 2.0f * half}, flicker,
                       gfx::Blend::Additive);
        torchFlame_->draw(clock_ + i * 0.31f, kTorchX[i], kTorchY);
    }
}

void Game::drawParticles(const std::vector<Particle>& particles) const {
    for (const Particle& p : particles) {
        const float t = p.age / p.life;
        const float alpha = p.brightness * (p.fadeIn ? std::sin(std::clamp(t, 0.0f, 1.0f) * kPi) : 1.0f - t);
        const float half = p.image->width() * 0.5f * (1.0f - 0.4f * t);
        gfx::drawImage(*p.image, {p.x - half, p.y - half, 2.0f * half, 2.0f * half}, alpha, p.blend);
    }
}

void Game::drawBrick(const Brick& brick) const {
    const bool animating = brick.hitSeconds >= 0.0f;
    if (animating && brick.unbreakable()) {
        obsidianClang_->draw(brick.hitSeconds, brick.centerX(), brick.centerY());
        return;
    }
    float dx = 0.0f;
    float dy = 0.0f;
    if (animating) {
        const auto& nudge = kHitShake[hitFlash_->frameAt(brick.hitSeconds)];
        dx = nudge[0];
        dy = nudge[1];
    }
    const gfx::Texture& image = *brickImages_[static_cast<int>(brick.type)][brick.variant][brick.cracks()];
    gfx::drawImage(image, {brick.x + dx, brick.y + dy, Brick::kWidth, Brick::kHeight});
    if (animating) {
        hitFlash_->draw(brick.hitSeconds, brick.centerX() + dx, brick.centerY() + dy, 0.0f, gfx::Blend::Additive);
    }
}

void Game::drawBall(const Ball& ball) const {
    const float t = static_cast<float>(pendingSeconds_ / kStepSeconds);
    const float x = ball.previousX + (ball.x - ball.previousX) * t;
    const float y = ball.previousY + (ball.y - ball.previousY) * t;
    ballGlowPulse_->draw(clock_, x, y, 0.0f, gfx::Blend::Additive);
    if (state_.active(Effect::Fireball)) {
        // The flame points up in the sprite; this turns it to trail behind the ball.
        ballFire_->draw(clock_, x, y, std::atan2(ball.dy, ball.dx) - kPi * 0.5f);
    } else {
        gfx::drawImage(*ballImage_, {x - Ball::kRadius, y - Ball::kRadius, 2.0f * Ball::kRadius, 2.0f * Ball::kRadius});
    }
}

void Game::draw() const {
    // Under the shaken copy, so the edges it uncovers show the wall rather than black.
    gfx::drawImage(*background_, {0.0f, 0.0f, kFieldWidth, kFieldHeight});
    gfx::setOffset(shakeX_, shakeY_);
    gfx::drawImage(*background_, {0.0f, 0.0f, kFieldWidth, kFieldHeight});

    drawTorches();
    drawParticles(dustMotes_);
    drawParticles(embers_);

    for (const Brick& brick : state_.bricks) {
        drawBrick(brick);
    }

    // Frames fall between game steps, so moving things are drawn part way from the last step to this one.
    // Otherwise a frame would show a whole step more or less than its neighbours, which looks like stutter.
    const float t = static_cast<float>(pendingSeconds_ / kStepSeconds);
    // How long ago lasers and power-ups, which move in straight lines, were where they are drawn.
    const float behind = state_.phase == Phase::Playing ? (1.0f - t) * static_cast<float>(kStepSeconds) : 0.0f;

    for (const Laser& laser : state_.lasers) {
        laserShot_->draw(clock_, laser.x, laser.y + Laser::kSpeed * behind + Laser::kHeight * 0.5f, 0.0f, gfx::Blend::Additive);
    }
    for (const PowerUp& powerUp : state_.powerUps) {
        powerUpAnimations_[static_cast<int>(powerUp.kind)]->draw(clock_, powerUp.x,
                                                                   powerUp.y - powerUp.speed * behind);
    }

    const int paddleSize = static_cast<int>(state_.player.size());
    Rect paddle = state_.player.rect();
    const float paddleX = state_.previousPaddleX + (state_.player.centerX() - state_.previousPaddleX) * t;
    paddle.x = paddleX - paddle.w * 0.5f;
    if (paddleGlowSeconds_ >= 0.0f) {
        paddleGlow_[paddleSize]->draw(paddleGlowSeconds_, paddleX, paddle.y + paddle.h * 0.5f);
    } else {
        gfx::drawImage(*paddleImages_[paddleSize], {paddle.x, paddle.y, paddle.w, paddle.h});
    }

    drawParticles(trail_);
    for (const Ball& ball : state_.balls) {
        drawBall(ball);
    }
    for (const OneShot& shot : oneShots_) {
        shot.animation->draw(shot.age, shot.x, shot.y, shot.rotation, shot.blend);
    }

    gfx::setOffset(0.0f, 0.0f);

    for (const FloatingText& text : floatingTexts_) {
        const float size = 44.0f;
        font_->draw(text.text, text.x - font_->width(text.text, size) * 0.5f, text.y, size,
                    {1.0f, 0.95f, 0.6f, 1.0f - text.age / kFloatingTextSeconds});
    }

    if (state_.phase == Phase::Ready || state_.phase == Phase::LevelComplete || state_.phase == Phase::GameOver ||
        state_.phase == Phase::Won) {
        drawBanner(message_);
        if ((state_.phase == Phase::GameOver || state_.phase == Phase::Won) && newBest_) {
            // Under the banner, above the paddle.
            const std::string text = "New best score!";
            const float size = 40.0f;
            gfx::Color color = kMessageColor;
            color.a = std::min(bannerSeconds_ / kBannerGrowSeconds, 1.0f);
            font_->draw(text, (kFieldWidth - font_->width(text, size)) * 0.5f, 925.0f, size, color);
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
        font_->draw(text, panel.x + (panel.w - font_->width(text, size)) * 0.5f, y, size, color);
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
        font_->draw(options[i], button.x + (button.w - font_->width(options[i], size)) * 0.5f,
                    button.y + (button.h - size * 1.15f) * 0.5f, size, selected ? kMessageColor : kWhite);
    }
    centred(std::string("Up / Down - Choose    Enter - Confirm    Esc - ") + (start ? "Quit" : "Back"),
            panel.y + 380.0f, 22.0f, {1.0f, 1.0f, 1.0f, 0.6f});
}

void Game::drawMessage(const std::string& text) const {
    // As big as fits the field, up to the size the font is sharp at.
    const float size = std::min(1600.0f / font_->width(text, 1.0f), 90.0f);
    const float x = (kFieldWidth - font_->width(text, size)) * 0.5f;
    // Between the lowest brick row of the tallest level and the paddle.
    const float y = 840.0f - 0.5f * size;
    font_->draw(text, x, y, size, kMessageColor);
}

void Game::drawBanner(const std::string& text) const {
    const float t = std::min(bannerSeconds_ / kBannerGrowSeconds, 1.0f);
    const float scale = 0.3f + 0.7f * (1.0f - (1.0f - t) * (1.0f - t) * (1.0f - t));
    const float width = bannerImage_->width() * scale;
    const float height = bannerImage_->height() * scale;
    gfx::drawImage(*bannerImage_, {(kFieldWidth - width) * 0.5f, kBannerCentreY - height * 0.5f, width, height}, t);

    const float size = std::min(780.0f / font_->width(text, 1.0f), 90.0f) * scale;
    gfx::Color color = kMessageColor;
    color.a = t;
    // The capitals of this font sit just below the middle of the line.
    font_->draw(text, (kFieldWidth - font_->width(text, size)) * 0.5f, kBannerCentreY - 0.57f * size, size, color);
}

void Game::drawHud() const {
    const float size = 40.0f;
    const float spacing = 60.0f;
    const float textY = kPanelY + (kPanelHeight - size * 1.15f) * 0.5f;
    const float panelStep = kPanelWidth + 10.0f;

    auto panel = [&](int index) {
        const float x = 20.0f + index * panelStep;
        gfx::drawImage(*panelImage_, {x, kPanelY, kPanelWidth, kPanelHeight});
        return x;
    };
    auto centred = [&](float panelX, float width) { return panelX + (kPanelWidth - width) * 0.5f; };

    // The score with the best score in smaller type below it.
    const float scoreSize = 34.0f;
    const float bestSize = 26.0f;
    const float scoreY = kPanelY + (kPanelHeight - (scoreSize + bestSize) * 1.15f) * 0.5f;
    const float scorePanel = panel(0);
    const std::string score = "Score: " + std::to_string(state_.score);
    font_->draw(score, centred(scorePanel, font_->width(score, scoreSize)), scoreY, scoreSize, kHudColor);
    const std::string best = "Best: " + std::to_string(bestScore_);
    font_->draw(best, centred(scorePanel, font_->width(best, bestSize)), scoreY + scoreSize * 1.15f, bestSize,
                {kHudColor.r, kHudColor.g, kHudColor.b, 0.7f});

    // Lives can pile up past what fits as a row of icons, so one icon and a count.
    const std::string lives = "x " + std::to_string(state_.lives);
    const float iconGap = 12.0f;
    const float iconSize = static_cast<float>(lifeIcon_->width());
    const float livesX = centred(panel(1), iconSize + iconGap + font_->width(lives, size));
    gfx::drawImage(*lifeIcon_, {livesX, kPanelY + (kPanelHeight - iconSize) * 0.5f, iconSize, iconSize});
    font_->draw(lives, livesX + iconSize + iconGap, textY, size, kHudColor);

    const std::string level = "Level " + std::to_string(state_.levelIndex + 1) + "/" + std::to_string(levels().size());
    font_->draw(level, centred(panel(2), font_->width(level, size)), textY, size, kHudColor);

    const std::string help = "H - Help";
    float right = kFieldWidth - 40.0f - font_->width(help, size);
    font_->draw(help, right, textY, size, {1.0f, 1.0f, 1.0f, 0.6f});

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
        gfx::drawImage(*powerUpImages_[static_cast<int>(kEffectIcons[effect])], {right, iconY, icon, icon});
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
        font_->draw(text, panel.x + (panel.w - font_->width(text, size)) * 0.5f, y, size, color);
    };
    centred("Brake The Bricks 2.0", panel.y + 30.0f, 66.0f, kMessageColor);
    centred("Left / Right - Move    Enter - Start / Pause", panel.y + 115.0f, 33.0f, kWhite);
    centred("Space - Launch / Fire lasers    M - Sound    F11 - Fullscreen    Esc - Quit", panel.y + 155.0f, 33.0f, kWhite);

    const float icon = 64.0f;
    const float rowHeight = 120.0f;
    for (int kind = 0; kind < kPowerUpKindCount; ++kind) {
        const float x = panel.x + 80.0f + (kind / 4) * 560.0f;
        const float y = panel.y + 240.0f + (kind % 4) * rowHeight;
        gfx::drawImage(*powerUpImages_[kind], {x, y, icon, icon});
        const auto powerUp = static_cast<PowerUpKind>(kind);
        font_->draw(powerUpName(powerUp), x + icon + 24.0f, y - 8.0f, 44.0f, kMessageColor);
        font_->draw(powerUpDescription(powerUp), x + icon + 24.0f, y + 40.0f, 33.0f, kWhite);
    }

    centred("Debug: Q clear level, W/E paddle size, R random power-up, 1-8 drop power-up", panel.y + 787.0f, 22.0f,
            {1.0f, 1.0f, 1.0f, 0.6f});
    centred("H - Close help", panel.y + 817.0f, 22.0f, {1.0f, 1.0f, 1.0f, 0.6f});
}

}  // namespace btb
