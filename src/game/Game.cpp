#include "game/Game.h"

#include "core/GameConstants.h"
#include "core/Random.h"

#include <GLFW/glfw3.h>
#include <algorithm>
#include <cmath>
#include <filesystem>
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

// The demo starts after this long on the title screen without a key, click or move.
constexpr double kDemoDelaySeconds = 20.0;
// The last game is shown as the demo if it lasted at least this many steps (30 s); otherwise the bundled one is.
constexpr long kMinDemoSteps = 30 * 240;

// How long a level's or game's end is shown before a click or A, which also fires lasers, can dismiss it.
constexpr float kBannerHoldSeconds = 0.8f;

constexpr float kBallLostY = 1040.0f;

constexpr float kShakeBrick = 4.0f;
constexpr float kShakeGold = 8.0f;
constexpr float kShakeExplosion = 14.0f;
// How far past its edges an explosive brick reaches: into the bricks beside, above, below and diagonally next to it,
// rows offset by half a brick included, but not the ones beyond.
constexpr float kBlastReachX = 40.0f;
constexpr float kBlastReachY = 30.0f;
constexpr int kStepsPerTrailParticle = 2;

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
    : art_(dataDir),
      visuals_(art_),
      view_(art_),
      hud_(art_),
      levels_(loadLevels(dataDir + "/assets/levels")),
      saveFile_(savePath),
      settingsFile_(savePath),
      highScoreFile_(savePath),
      replayPath_(savePath.empty() ? std::string()
                                   : (std::filesystem::path(savePath).parent_path() / "replay.txt").string()),
      demoPath_(dataDir + "/assets/replays/demo.txt") {
    settings_ = settingsFile_.load();
    mixer_.setMusicVolume(static_cast<float>(settings_.musicVolume) / Settings::kMaxVolume);
    mixer_.setEffectsVolume(static_cast<float>(settings_.soundVolume) / Settings::kMaxVolume);
    screen_.levelCount = static_cast<int>(levels_.size());
    screen_.highScores = highScoreFile_.load();
    screen_.bestScore = screen_.highScores.empty() ? 0 : screen_.highScores.front().score;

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

void Game::save() {
    if (playback_) {
        stopPlayback();
    }
    if (recording_) {
        Replay soFar = *recording_;
        soFar.steps = recordedSteps_;
        saveReplay(soFar, replayPath_);
    }
    if (screen_.enteringInitials) {
        confirmInitials();  // closing the window keeps the score, with the initials as they are
    }
    saveFile_.save(state_);
}

bool Game::load() {
    std::optional<GameState> saved = saveFile_.load(static_cast<int>(levels_.size()));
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
    showPhaseMessage();
    return true;
}

void Game::showPhaseMessage() {
    // A game left mid-play comes back paused, so it waits for the player.
    switch (state_.phase) {
        case Phase::Ready:
            showMessage(Phase::Ready, kStartMessage);
            break;
        case Phase::LifeLost:
            showMessage(Phase::LifeLost, "");
            break;
        case Phase::LevelComplete:
            showMessage(Phase::LevelComplete, levelName());
            break;
        case Phase::Won:
            showMessage(Phase::Won, "WIN!");
            break;
        case Phase::GameOver:
            showMessage(Phase::GameOver, "GAME OVER");
            break;
        default:
            showMessage(Phase::Paused, "PAUSE");
            break;
    }
}

void Game::newGame() {
    recording_.reset();  // the game being left was saved with its replay; the new one is recorded afresh
    state_.levelIndex = 0;
    state_.score = 0;
    screen_.newBest = false;
    state_.lives = kPlayerDefaultLives;
    startLevel();
    showMessage(Phase::Ready, kStartMessage);
}

void Game::startLevel() {
    state_.levelStartScore = state_.score;
    state_.bricks = buildLevel(currentLevel());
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
    playSound(static_cast<Sound>(static_cast<int>(first) + effectRandomInt(3)), x, volume);
}

void Game::launch() {
    state_.phase = Phase::Playing;
    if (releaseStuckBalls()) {
        playSound(Sound::BallLaunch, state_.player.centerX());
    }
}

void Game::pause() {
    if (playback_) {
        stopPlayback();  // the window lost the focus during a replay: back to the player's own game
    }
    if (state_.phase != Phase::Playing) {
        return;
    }
    showMessage(Phase::Paused, "PAUSE");
    playSound(Sound::UiPause);
    save();
    openMenu(Menu::Pause);
}

void Game::openMenu(Menu menu) {
    screen_.menu = menu;
    screen_.menuChoice = 0;  // so pressing Enter by habit neither quits nor drops the saved game
}

int Game::menuItemCount() const {
    switch (screen_.menu) {
        case Menu::Start:
            return 2;
        case Menu::Pause:
            return 6;
        case Menu::Settings:
            return 4;
        case Menu::None:
            break;
    }
    return 0;
}

MenuView Game::menuView() const {
    MenuView view;
    view.choice = screen_.menuChoice;
    switch (screen_.menu) {
        case Menu::Start:
            view.title = "Welcome back";
            view.note = "Saved game: level " + std::to_string(state_.levelIndex + 1) + ", score " +
                        std::to_string(state_.score) + ", lives " + std::to_string(state_.lives);
            view.items = {{"Continue"}, {"New game"}};
            view.hint = "Up / Down - Choose    Enter - Confirm    Esc - Quit";
            break;
        case Menu::Pause:
            view.title = "Paused";
            if (state_.phase != Phase::GameOver) {
                view.note = "Quitting saves your game.";
            }
            view.items = {{"Resume"}, {"Restart level"}, {"High scores"}, {"Watch last game"}, {"Settings"}, {"Quit"}};
            view.hint = "Up / Down - Choose    Enter - Confirm    Esc - Resume";
            break;
        case Menu::Settings:
            view.title = "Settings";
            view.note = "M mutes everything at any time.";
            view.items = {{"Music", "", settings_.musicVolume},
                          {"Sound", "", settings_.soundVolume},
                          {"Fullscreen", settings_.fullscreen ? "On" : "Off"},
                          {"Back"}};
            view.hint = "Up / Down - Choose    Left / Right - Change    Esc - Back";
            break;
        case Menu::None:
            break;
    }
    return view;
}

void Game::onMenuKey(int key) {
    const int count = menuItemCount();
    switch (key) {
        case GLFW_KEY_ESCAPE:
            playSound(Sound::UiClick);
            if (screen_.menu == Menu::Start) {
                quitRequested_ = true;  // nothing has been played yet, and the saved game stays
            } else if (screen_.menu == Menu::Settings) {
                openMenu(screen_.menuBehindSettings);
                screen_.menuChoice = 4;  // back on Settings
            } else {
                resume();
            }
            break;
        case GLFW_KEY_UP:
            screen_.menuChoice = (screen_.menuChoice + count - 1) % count;
            playSound(Sound::UiHover);
            break;
        case GLFW_KEY_DOWN:
        case GLFW_KEY_TAB:
            screen_.menuChoice = (screen_.menuChoice + 1) % count;
            playSound(Sound::UiHover);
            break;
        case GLFW_KEY_LEFT:
        case GLFW_KEY_RIGHT:
            if (screen_.menu == Menu::Settings) {
                changeSetting(screen_.menuChoice, key == GLFW_KEY_RIGHT ? 1 : -1, false);
            }
            break;
        case GLFW_KEY_ENTER:
        case GLFW_KEY_KP_ENTER:
        case GLFW_KEY_SPACE:
            playSound(Sound::UiClick);
            chooseFromMenu();
            break;
    }
}

void Game::changeSetting(int item, int step, bool wrap) {
    auto change = [&](int& volume) {
        volume += step;
        if (wrap && volume > Settings::kMaxVolume) {
            volume = 0;
        }
        volume = std::clamp(volume, 0, Settings::kMaxVolume);
    };
    switch (item) {
        case 0:
            change(settings_.musicVolume);
            break;
        case 1:
            change(settings_.soundVolume);
            break;
        case 2:
            settings_.fullscreen = !settings_.fullscreen;
            break;
        default:
            return;
    }
    applySettings();
    playSound(Sound::UiHover);  // at the new sound volume
}

void Game::applySettings() {
    mixer_.setMusicVolume(static_cast<float>(settings_.musicVolume) / Settings::kMaxVolume);
    mixer_.setEffectsVolume(static_cast<float>(settings_.soundVolume) / Settings::kMaxVolume);
    settingsFile_.save(settings_);
}

void Game::toggleFullscreen() {
    settings_.fullscreen = !settings_.fullscreen;
    settingsFile_.save(settings_);
}

void Game::resume() {
    screen_.menu = Menu::None;
    if (state_.phase == Phase::Paused) {
        state_.phase = Phase::Playing;  // choosing to resume is enough, without another Enter to unpause
    }
}

void Game::restartLevel() {
    if (state_.phase == Phase::GameOver) {
        // Like Enter after a game over: the level again, with a fresh score and lives.
        state_.score = 0;
        screen_.newBest = false;
        state_.lives = kPlayerDefaultLives;
    } else {
        state_.score = state_.levelStartScore;
    }
    startLevel();
    showMessage(Phase::Ready, kStartMessage);
    playSound(Sound::UiStoneDoor);
}

void Game::chooseFromMenu() {
    const int choice = screen_.menuChoice;
    switch (screen_.menu) {
        case Menu::Start:
            if (choice == 1) {
                screen_.menu = Menu::None;
                newGame();
            } else {
                resume();
            }
            break;
        case Menu::Pause:
            switch (choice) {
                case 0:
                    resume();
                    break;
                case 1:
                    screen_.menu = Menu::None;
                    command(Command::Restart);
                    break;
                case 2:
                    screen_.menu = Menu::None;
                    screen_.showingScores = true;
                    screen_.highlightRank = -1;
                    screen_.scoresFromMenu = true;
                    break;
                case 3:
                    screen_.menuChoice = 3;  // where the menu comes back to afterwards
                    if (!startPlayback(false)) {
                        playSound(Sound::PowerDownCurse);  // nothing to watch
                    }
                    break;
                case 4:
                    screen_.menuBehindSettings = Menu::Pause;
                    openMenu(Menu::Settings);
                    break;
                default:
                    quitRequested_ = true;
                    break;
            }
            break;
        case Menu::Settings:
            if (choice == 3) {
                openMenu(screen_.menuBehindSettings);
                screen_.menuChoice = 4;
            } else {
                changeSetting(choice, 1, true);  // Enter steps a volume up and round, so a gamepad's A is enough
            }
            break;
        case Menu::None:
            break;
    }
}

void Game::onKeyPress(int key) {
    idleSeconds_ = 0.0;
    if (playback_) {
        stopPlayback();
        return;
    }
    if (screen_.enteringInitials) {
        onInitialsKey(key);
        return;
    }
    if (screen_.showingScores) {
        if (key == GLFW_KEY_ENTER || key == GLFW_KEY_KP_ENTER || key == GLFW_KEY_ESCAPE || key == GLFW_KEY_SPACE) {
            closeScores();
        }
        return;
    }
    if (screen_.menu != Menu::None) {
        onMenuKey(key);
        return;
    }
    if (key == GLFW_KEY_ESCAPE) {
        if (screen_.helpVisible) {
            screen_.helpVisible = false;
        } else if (state_.phase == Phase::Playing) {
            pause();
        } else {
            openMenu(Menu::Pause);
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
                case Phase::LifeLost:
                case Phase::GameOver:
                case Phase::Won:
                case Phase::LevelComplete:
                    command(Command::Proceed);
                    break;
                case Phase::Paused:
                    state_.phase = Phase::Playing;
                    playSound(Sound::UiPause);
                    break;
                case Phase::Playing:
                    pause();
                    break;
            }
            break;

        case GLFW_KEY_SPACE:
            if (state_.phase == Phase::Ready || state_.phase == Phase::LifeLost) {
                command(Command::Launch);
            } else if (state_.phase == Phase::Playing) {
                command(Command::Fire);
            }
            break;

        default:
            if (kDebugKeys && isDebugKey(key)) {
                command(Command::Debug, key);
            }
            break;
    }
}

bool Game::isDebugKey(int key) {
    return key == GLFW_KEY_Q || key == GLFW_KEY_W || key == GLFW_KEY_E || key == GLFW_KEY_R ||
           (key >= GLFW_KEY_1 && key < GLFW_KEY_1 + kPowerUpKindCount);
}

void Game::command(Command what, int argument) {
    if (!playback_) {
        beginRecording();
        recording_->events.push_back({recordedSteps_, what, argument});
    }
    perform(what, argument);
}

void Game::perform(Command what, int argument) {
    switch (what) {
        case Command::Proceed:
            switch (state_.phase) {
                case Phase::Ready:
                    playSound(Sound::UiStoneDoor);
                    launch();
                    break;
                case Phase::LifeLost:
                    launch();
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
                case Phase::Won:  // on to endless mode
                case Phase::LevelComplete:
                    startLevel();
                    playSound(Sound::UiStoneDoor);
                    launch();
                    break;
                default:
                    break;
            }
            break;
        case Command::Launch:
            launch();
            break;
        case Command::Fire:
            fire();
            break;
        case Command::Restart:
            restartLevel();
            break;
        case Command::Debug:
            onDebugKey(argument);
            break;
    }
}

void Game::beginRecording() {
    if (recording_ || playback_) {
        return;
    }
    recording_.emplace();
    recording_->seed = newRandomSeed();
    seedRandom(recording_->seed);
    recording_->startState = SaveFile::toText(state_);
    recordedSteps_ = 0;
}

void Game::recordInput(const PaddleInput& input) {
    const Replay::Input entry{recordedSteps_, input.direction, input.targetX.has_value(), input.targetX.value_or(0.0f)};
    auto& inputs = recording_->inputs;
    if (!inputs.empty()) {
        const Replay::Input& last = inputs.back();
        if (last.direction == entry.direction && last.hasTarget == entry.hasTarget &&
            (!entry.hasTarget || last.targetX == entry.targetX)) {
            return;  // only changes are kept
        }
    }
    inputs.push_back(entry);
}

bool Game::onTitle() const {
    return state_.phase == Phase::Ready && state_.levelIndex == 0 && state_.score == 0 &&
           state_.lives == kPlayerDefaultLives && screen_.menu == Menu::None && !screen_.helpVisible &&
           !screen_.enteringInitials && !screen_.showingScores && !playback_;
}

bool Game::startPlayback(bool demo) {
    // The player's last game if it can be played (and, for the demo, is long enough), else the bundled demo.
    std::optional<Replay> replay;
    std::optional<GameState> start;
    for (const std::string& path : {replayPath_, demoPath_}) {
        replay = loadReplay(path);
        if (!replay || (demo && path == replayPath_ && replay->steps < kMinDemoSteps)) {
            continue;
        }
        start = SaveFile::fromText(replay->startState, static_cast<int>(levels_.size()), true);
        if (start) {
            break;
        }
    }
    if (!start) {
        return false;
    }
    stash_ = Stash{state_, screen_.message, randomState(), screen_.menu, screen_.menuChoice};
    state_ = std::move(*start);
    seedRandom(replay->seed);
    playback_.emplace();
    playback_->replay = std::move(*replay);
    screen_.menu = Menu::None;
    screen_.replayLabel = demo ? "DEMO" : "REPLAY";
    if (demo) {
        mixer_.setEffectsVolume(0.0f);  // the title screen stays quiet
    }
    visuals_.clearTexts();
    visuals_.clearLevel();
    rememberPositions();
    pendingSeconds_ = 0.0;
    showPhaseMessage();
    return true;
}

void Game::stopPlayback() {
    if (!playback_) {
        return;
    }
    playback_.reset();
    state_ = std::move(stash_->state);
    restoreRandom(stash_->random);
    screen_.menu = stash_->menu;
    screen_.menuChoice = stash_->menuChoice;
    showMessage(state_.phase, stash_->message);
    stash_.reset();
    screen_.replayLabel.clear();
    mixer_.setEffectsVolume(static_cast<float>(settings_.soundVolume) / Settings::kMaxVolume);
    visuals_.clearTexts();
    visuals_.clearLevel();
    rememberPositions();
    pendingSeconds_ = 0.0;
    idleSeconds_ = 0.0;
}

void Game::updatePlayback(double seconds) {
    visuals_.update(static_cast<float>(seconds), state_);
    pendingSeconds_ += seconds;
    int steps = 0;
    while (pendingSeconds_ >= kStepSeconds && steps < kMaxStepsPerUpdate) {
        pendingSeconds_ -= kStepSeconds;
        ++steps;
        Playback& playback = *playback_;
        const Replay& replay = playback.replay;
        if (playback.step >= replay.steps) {
            stopPlayback();
            return;
        }
        while (playback.nextEvent < replay.events.size() && replay.events[playback.nextEvent].step == playback.step) {
            const Replay::Event& event = replay.events[playback.nextEvent++];
            perform(event.command, event.argument);
        }
        while (playback.nextInput < replay.inputs.size() && replay.inputs[playback.nextInput].step == playback.step) {
            const Replay::Input& input = replay.inputs[playback.nextInput++];
            playback.input.direction = input.direction;
            playback.input.targetX = input.hasTarget ? std::optional<float>(input.targetX) : std::nullopt;
        }
        step(playback.input);
        ++playback.step;
    }
    if (steps == kMaxStepsPerUpdate) {
        pendingSeconds_ = 0.0;
    }
}

void Game::onDebugKey(int key) {
    switch (key) {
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
            dropRandomPowerUp(state_.player.centerX(), Player::kTop - 400.0f);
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

void Game::onMainButton() {
    idleSeconds_ = 0.0;
    if (playback_) {
        stopPlayback();
        return;
    }
    if (screen_.enteringInitials) {
        if (visuals_.bannerSeconds() < kBannerHoldSeconds) {
            return;  // probably still meant as a shot
        }
        // A steps along the letters and finishes on the last one; a click finishes.
        if (screen_.initialsCursor < kInitialsLength - 1) {
            onInitialsKey(GLFW_KEY_RIGHT);
        } else {
            confirmInitials();
        }
        return;
    }
    if (screen_.showingScores) {
        closeScores();
        return;
    }
    if (screen_.helpVisible) {
        onKeyPress(GLFW_KEY_H);
        return;
    }
    if (screen_.menu == Menu::None) {
        switch (state_.phase) {
            case Phase::Ready:
            case Phase::LifeLost:
            case Phase::Playing:
                onKeyPress(GLFW_KEY_SPACE);
                return;
            case Phase::LevelComplete:
            case Phase::GameOver:
            case Phase::Won:
                if (visuals_.bannerSeconds() < kBannerHoldSeconds) {
                    return;  // probably still meant as a shot
                }
                break;
            case Phase::Paused:
                break;
        }
    }
    onKeyPress(GLFW_KEY_ENTER);
}

void Game::onBackButton() {
    idleSeconds_ = 0.0;
    if (playback_) {
        stopPlayback();
        return;
    }
    if (screen_.enteringInitials) {
        onInitialsKey(GLFW_KEY_LEFT);
        return;
    }
    if (screen_.showingScores) {
        closeScores();
        return;
    }
    if (screen_.helpVisible || screen_.menu == Menu::Pause || screen_.menu == Menu::Settings) {
        onKeyPress(GLFW_KEY_ESCAPE);
    }
}

void Game::onMouseMove(float x, float y) {
    idleSeconds_ = 0.0;
    if (screen_.menu == Menu::None) {
        return;
    }
    const int choice = Hud::menuChoiceAt(menuItemCount(), x, y);
    if (choice != -1 && choice != screen_.menuChoice) {
        screen_.menuChoice = choice;
        playSound(Sound::UiHover);
    }
}

void Game::onClick(float x, float y) {
    idleSeconds_ = 0.0;
    if (playback_) {
        stopPlayback();
        return;
    }
    if (screen_.enteringInitials) {
        if (visuals_.bannerSeconds() >= kBannerHoldSeconds) {
            confirmInitials();
        }
        return;
    }
    if (screen_.menu != Menu::None) {
        const int count = menuItemCount();
        const int choice = Hud::menuChoiceAt(count, x, y);
        if (choice == -1) {
            return;
        }
        screen_.menuChoice = choice;
        if (screen_.menu == Menu::Settings && choice < 2) {
            // On a volume bar: the level where it was clicked.
            const gfx::Rect bar = Hud::menuSlider(count, choice);
            const int level = static_cast<int>(std::lround((x - bar.x) / bar.w * Settings::kMaxVolume));
            int& volume = choice == 0 ? settings_.musicVolume : settings_.soundVolume;
            changeSetting(choice, std::clamp(level, 0, Settings::kMaxVolume) - volume, false);
            return;
        }
    }
    onMainButton();
}

bool Game::paddleMoves() const {
    return !playback_ && !screen_.helpVisible && screen_.menu == Menu::None && !screen_.enteringInitials && !screen_.showingScores &&
           (state_.phase == Phase::Ready || state_.phase == Phase::LifeLost || state_.phase == Phase::Playing);
}

void Game::update(double seconds, const PaddleInput& input) {
    const bool moved = input.direction != 0.0f || input.targetX != lastTargetX_;
    lastTargetX_ = input.targetX;
    if (moved) {
        idleSeconds_ = 0.0;
    }
    if (playback_) {
        if (input.direction != 0.0f) {
            stopPlayback();  // the arrow keys or a stick take over
        } else {
            updatePlayback(seconds);
        }
        return;
    }
    if (screen_.helpVisible || screen_.menu != Menu::None || screen_.showingScores) {
        return;
    }
    idleSeconds_ += seconds;
    if (onTitle() && idleSeconds_ >= kDemoDelaySeconds) {
        idleSeconds_ = 0.0;
        if (startPlayback(true)) {
            return;
        }
    }

    visuals_.update(static_cast<float>(seconds), state_);

    pendingSeconds_ += seconds;
    int steps = 0;
    while (pendingSeconds_ >= kStepSeconds && steps < kMaxStepsPerUpdate) {
        pendingSeconds_ -= kStepSeconds;
        ++steps;
        // Before the first command, steps outside play only move the paddle, which the recording's start state
        // catches when it begins: idling on the title or game-over screen records nothing.
        if (state_.phase == Phase::Playing) {
            beginRecording();
        }
        if (recording_) {
            recordInput(input);
        }
        step(input);
        if (!recording_) {
            continue;
        }
        ++recordedSteps_;
        if (recordingEnds_) {
            recordingEnds_ = false;
            recording_->steps = recordedSteps_;
            saveReplay(*recording_, replayPath_);
            recording_.reset();  // the next game is a new recording
        }
    }
    if (steps == kMaxStepsPerUpdate) {
        pendingSeconds_ = 0.0;
    }
    if (state_.score > screen_.bestScore && !playback_) {
        screen_.bestScore = state_.score;
        screen_.newBest = true;
    }
}

void Game::movePaddle(const PaddleInput& input, float seconds) {
    if (input.direction == 0.0f && input.targetX) {
        state_.player.moveTowards(*input.targetX, seconds);
    } else {
        state_.player.move(input.direction, seconds);
    }
}

void Game::step(const PaddleInput& input) {
    const float seconds = static_cast<float>(kStepSeconds);
    rememberPositions();
    switch (state_.phase) {
        case Phase::Ready:
        case Phase::LifeLost:
            movePaddle(input, seconds);
            for (Ball& ball : state_.balls) {
                followPaddle(ball, state_.player);
            }
            break;
        case Phase::Playing:
            movePaddle(input, seconds);
            moveBricks(seconds);
            healBricks(seconds);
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
                state_.levelStartScore = state_.score;  // a restart from the level-complete screen starts the next level
                const bool lastLevel = state_.levelIndex == static_cast<int>(levels_.size()) - 1;
                ++state_.levelIndex;
                if (endless()) {
                    state_.endlessSeed = static_cast<unsigned>(randomInt(1 << 30));
                }
                if (lastLevel) {
                    showMessage(Phase::Won, "WIN!");
                } else {
                    showMessage(Phase::LevelComplete, levelName());
                }
            }
            break;
        default:
            break;
    }
}

void Game::moveBricks(float seconds) {
    for (Brick& brick : state_.bricks) {
        if (brick.vx == 0.0f) {
            continue;
        }
        const float from = brick.x;
        brick.x += brick.vx * seconds;
        const Rect rect = brick.rect();
        const bool blocked = rect.x < kWallLeft || rect.x + rect.w > kWallRight ||
                             std::any_of(state_.bricks.begin(), state_.bricks.end(), [&](const Brick& other) {
                                 return &other != &brick && other.rect().intersects(rect);
                             });
        if (blocked) {
            brick.x = from;
            brick.vx = -brick.vx;
        }
    }
}

void Game::healBricks(float seconds) {
    for (Brick& brick : state_.bricks) {
        if (brick.type != BrickType::Healing || brick.cracks() == 0) {
            continue;
        }
        brick.healSeconds += seconds;
        if (brick.healSeconds >= Brick::kHealSeconds) {
            brick.healSeconds = 0.0f;
            ++brick.hitsLeft;
            visuals_.spawn(*art_.hitFlash, brick.centerX(), brick.centerY(), 0.0f, gfx::Blend::Additive);
            playSound(Sound::UiHover, brick.centerX(), 0.5f);
        }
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
                if (state_.active(Effect::Sticky)) {
                    ball.stuck = true;  // until Space, even if the effect runs out first
                    ball.stuckOffset = offset;
                }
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
    const Rect blast{rect.x - kBlastReachX, rect.y - kBlastReachY, rect.w + 2.0f * kBlastReachX, rect.h + 2.0f * kBlastReachY};
    state_.bricks.erase(state_.bricks.begin() + static_cast<std::ptrdiff_t>(index));

    state_.comboCount = state_.comboSeconds > 0.0f ? state_.comboCount + 1 : 1;
    state_.comboSeconds = kComboSeconds;
    const int multiplier = 1 + state_.comboCount / kComboBricks;
    if (state_.comboCount % kComboBricks == 0) {
        playSound(Sound::Combo, x);
        visuals_.showComboText(multiplier, x, y);
    }

    state_.score += (type == BrickType::Gold ? 10 + kGoldBonus : 10) * multiplier;
    visuals_.spawn(art_.shatter(type), x, y);
    playVariant(Sound::BrickBreak1, x);
    if (type == BrickType::Gold) {
        visuals_.spawn(*art_.sparkleBurst, x, y, 0.0f, gfx::Blend::Additive);
        playSound(Sound::GoldBrickHit, x);
    }
    visuals_.shakeScreen(type == BrickType::Gold ? kShakeGold : kShakeBrick);
    if (type == BrickType::Jade) {
        dropRandomPowerUp(x, y);
    }
    if (type == BrickType::Key &&
        std::none_of(state_.bricks.begin(), state_.bricks.end(), [](const Brick& b) { return b.type == BrickType::Key; })) {
        unlockObsidian();
    }
    if (type == BrickType::Explosive) {
        explode(blast);
    }
    return true;
}

void Game::unlockObsidian() {
    bool any = false;
    for (Brick& brick : state_.bricks) {
        if (brick.type == BrickType::Obsidian) {
            brick.type = BrickType::OpenObsidian;
            brick.hitSeconds = -1.0f;
            visuals_.spawn(*art_.impactSpark, brick.centerX(), brick.centerY(), 0.0f, gfx::Blend::Additive);
            any = true;
        }
    }
    if (any) {
        visuals_.showPowerUpText("Obsidian unlocked", kFieldWidth * 0.5f);
        playSound(Sound::UiStoneDoor);
    }
}

void Game::explode(const Rect& area) {
    const float x = area.x + area.w * 0.5f;
    const float y = area.y + area.h * 0.5f;
    visuals_.spawn(*art_.sparkleBurst, x, y, 0.0f, gfx::Blend::Additive);
    visuals_.spawn(*art_.impactDust, x, y + 20.0f);
    visuals_.shakeScreen(kShakeExplosion);
    playSound(Sound::GoldBrickHit, x);
    // The bricks that can break when the blast goes off, by position: smashing one can remove others (an explosive
    // brick sets off its own blast) or open obsidian, which this blast then leaves standing.
    std::vector<std::pair<float, float>> targets;
    for (const Brick& brick : state_.bricks) {
        if (!brick.unbreakable() && brick.rect().intersects(area)) {
            targets.emplace_back(brick.x, brick.y);
        }
    }
    for (const auto& [targetX, targetY] : targets) {
        const auto target = std::find_if(state_.bricks.begin(), state_.bricks.end(),
                                         [&](const Brick& brick) { return brick.x == targetX && brick.y == targetY; });
        if (target != state_.bricks.end()) {
            hitBrick(static_cast<size_t>(target - state_.bricks.begin()), true, x, y);
        }
    }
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

void Game::dropRandomPowerUp(float x, float y) {
    const bool multiballFalling =
        std::any_of(state_.powerUps.begin(), state_.powerUps.end(),
                    [](const PowerUp& powerUp) { return powerUp.kind == PowerUpKind::Multiball; });
    state_.powerUps.push_back(PowerUp::makeRandom(x, y, state_.balls.size() <= 1 && !multiballFalling));
    playSound(Sound::PowerUpSpawn, x);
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
                    copy.stuck = false;  // a held ball stays, and its copies fly off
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
        case PowerUpKind::Sticky:
            state_.effectSeconds[static_cast<int>(Effect::Sticky)] = kEffectSeconds[static_cast<int>(Effect::Sticky)];
            break;
        case PowerUpKind::Bonus:
            state_.score += 500;
            break;
    }
}

void Game::fire() {
    if (releaseStuckBalls()) {
        playSound(Sound::BallLaunch, state_.player.centerX());
        return;
    }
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
        // Straight up would just bounce between the paddle and the ceiling. Only for a new ball, which sits in the
        // middle: one caught by a sticky paddle goes where the player aims it.
        if (ball.stuckOffset == 0.0f && std::abs(ball.dx) < 0.17f) {
            ball.setAngle((randomInt(2) == 0 ? -1.0f : 1.0f) * randomFloat(0.26f, 0.52f));
        }
    }
    return released;
}

void Game::endGame() {
    if (playback_) {
        return;  // a replayed game over is not the player's
    }
    recordingEnds_ = true;  // written once the step that ended the game has counted
    screen_.bestScore = std::max(screen_.bestScore, state_.score);
    if (qualifies(screen_.highScores, state_.score)) {
        screen_.enteringInitials = true;
        screen_.initials = settings_.initials;
        screen_.initialsCursor = 0;
    }
}

void Game::confirmInitials() {
    const HighScore entry{state_.score, state_.levelIndex + 1, screen_.initials, today()};
    screen_.highlightRank = insertHighScore(screen_.highScores, entry);
    highScoreFile_.save(screen_.highScores);
    settings_.initials = screen_.initials;
    settingsFile_.save(settings_);
    screen_.enteringInitials = false;
    screen_.showingScores = true;
    screen_.scoresFromMenu = false;
    playSound(Sound::ExtraLife);
}

void Game::onInitialsKey(int key) {
    char& letter = screen_.initials[screen_.initialsCursor];
    if (key >= GLFW_KEY_A && key <= GLFW_KEY_Z) {
        letter = static_cast<char>('A' + (key - GLFW_KEY_A));
        screen_.initialsCursor = std::min(screen_.initialsCursor + 1, kInitialsLength - 1);
        playSound(Sound::UiHover);
        return;
    }
    switch (key) {
        case GLFW_KEY_UP:
            letter = letter >= 'Z' ? 'A' : static_cast<char>(letter + 1);
            playSound(Sound::UiHover);
            break;
        case GLFW_KEY_DOWN:
            letter = letter <= 'A' ? 'Z' : static_cast<char>(letter - 1);
            playSound(Sound::UiHover);
            break;
        case GLFW_KEY_LEFT:
        case GLFW_KEY_BACKSPACE:
            screen_.initialsCursor = std::max(screen_.initialsCursor - 1, 0);
            playSound(Sound::UiHover);
            break;
        case GLFW_KEY_RIGHT:
            screen_.initialsCursor = std::min(screen_.initialsCursor + 1, kInitialsLength - 1);
            playSound(Sound::UiHover);
            break;
        case GLFW_KEY_ENTER:
        case GLFW_KEY_KP_ENTER:
        case GLFW_KEY_ESCAPE:  // keeps the score with the initials shown, rather than losing it
            confirmInitials();
            break;
    }
}

void Game::closeScores() {
    screen_.showingScores = false;
    screen_.highlightRank = -1;
    playSound(Sound::UiClick);
    if (screen_.scoresFromMenu) {
        openMenu(Menu::Pause);
        screen_.menuChoice = 2;
    }
}

void Game::loseLife() {
    if (--state_.lives > 0) {
        resetPaddleAndBall();
        showMessage(Phase::LifeLost, "");
        playSound(Sound::LifeLost);
    } else {
        showMessage(Phase::GameOver, "GAME OVER");
        playSound(Sound::GameOver);
        endGame();
    }
}

float Game::ballSpeed() const {
    const float speed = currentLevel().ballSpeed;
    return state_.active(Effect::Slow) ? speed * kSlowFactor : speed;
}

bool Game::endless() const {
    return state_.levelIndex >= static_cast<int>(levels_.size());
}

Level Game::currentLevel() const {
    if (!endless()) {
        return levels_[state_.levelIndex];
    }
    const int round = state_.levelIndex - static_cast<int>(levels_.size()) + 1;
    return endlessLevel(state_.endlessSeed, round, levels_.back().ballSpeed);
}

std::string Game::levelName() const {
    return levelLabel(state_.levelIndex + 1, static_cast<int>(levels_.size()));
}

bool Game::levelCleared() const {
    return std::none_of(state_.bricks.begin(), state_.bricks.end(), [](const Brick& b) { return b.needed(); });
}

void Game::draw() const {
    view_.draw(state_, visuals_, static_cast<float>(pendingSeconds_ / kStepSeconds));
    const MenuView menu = menuView();
    hud_.draw(state_, screen_, visuals_.bannerSeconds(), screen_.menu != Menu::None ? &menu : nullptr);
}

}  // namespace btb
