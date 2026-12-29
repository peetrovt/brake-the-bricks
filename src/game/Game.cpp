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

// Keeps a long stall (window dragged, debugger) from replaying seconds of game at once.
constexpr int kMaxStepsPerUpdate = 60;

// The demo starts after this long on the title screen without a key, click or move.
constexpr double kDemoDelaySeconds = 20.0;
// The last game is shown as the demo if it lasted at least this many steps (30 s); otherwise the bundled one is.
constexpr long kMinDemoSteps = 30 * 240;

// How long a level's or game's end is shown before a click or A, which also fires lasers, can dismiss it.
constexpr float kBannerHoldSeconds = 0.8f;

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

}  // namespace

Game::Game(const std::string& dataDir, std::string savePath)
    : art_(dataDir),
      visuals_(art_),
      view_(art_),
      hud_(art_),
      levels_(loadLevels(dataDir + "/assets/levels")),
      saveFile_(savePath),
      settingsFile_(savePath),
      scores_(savePath),
      replayPath_(savePath.empty() ? std::string()
                                   : (std::filesystem::path(savePath).parent_path() / "replay.txt").string()),
      demoPath_(dataDir + "/assets/replays/demo.txt") {
    settings_ = settingsFile_.load();
    mixer_.setMusicVolume(static_cast<float>(settings_.musicVolume) / Settings::kMaxVolume);
    mixer_.setEffectsVolume(static_cast<float>(settings_.soundVolume) / Settings::kMaxVolume);
    screen_.levelCount = static_cast<int>(levels_.size());
    screen_.bestScore = scores_.best();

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
        menus_.open(Menu::Start);
    }
}

void Game::save() {
    if (player_) {
        stopPlayback();
    }
    if (recorder_.recording()) {
        saveReplay(recorder_.soFar(), replayPath_);
    }
    if (scores_.entering()) {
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
    recorder_.stop();  // the game being left was saved with its replay; the new one is recorded afresh
    state_.levelIndex = 0;
    state_.score = 0;
    screen_.newBest = false;
    state_.lives = kPlayerDefaultLives;
    startLevel();
    showMessage(Phase::Ready, kStartMessage);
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

void Game::pause() {
    if (player_) {
        stopPlayback();  // the window lost the focus during a replay: back to the player's own game
    }
    if (state_.phase != Phase::Playing) {
        return;
    }
    showMessage(Phase::Paused, "PAUSE");
    playSound(Sound::UiPause);
    save();
    menus_.open(Menu::Pause);
}

void Game::onMenuResult(const MenuResult& result) {
    if (result.click) {
        playSound(Sound::UiClick);
    }
    if (result.hover) {
        playSound(Sound::UiHover);
    }
    switch (result.action) {
        case MenuAction::None:
            break;
        case MenuAction::Continue:
        case MenuAction::Resume:
            resume();
            break;
        case MenuAction::NewGame:
            menus_.close();
            newGame();
            break;
        case MenuAction::Restart:
            menus_.close();
            command(Command::Restart);
            break;
        case MenuAction::ShowScores:
            menus_.close();
            scores_.showFromMenu();
            break;
        case MenuAction::WatchReplay:
            if (!startPlayback(false)) {
                playSound(Sound::PowerDownCurse);  // nothing to watch
            }
            break;
        case MenuAction::Quit:
            quitRequested_ = true;
            break;
        case MenuAction::ChangeSetting:
            changeSetting(result.item, result.step, result.wrap);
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
    menus_.close();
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

void Game::onKeyPress(int key) {
    idleSeconds_ = 0.0;
    if (player_) {
        stopPlayback();
        return;
    }
    if (scores_.entering()) {
        onInitialsKey(key);
        return;
    }
    if (scores_.showing()) {
        if (key == GLFW_KEY_ENTER || key == GLFW_KEY_KP_ENTER || key == GLFW_KEY_ESCAPE || key == GLFW_KEY_SPACE) {
            closeScores();
        }
        return;
    }
    if (menus_.isOpen()) {
        onMenuResult(menus_.onKey(key));
        return;
    }
    if (key == GLFW_KEY_ESCAPE) {
        if (screen_.helpVisible) {
            screen_.helpVisible = false;
        } else if (state_.phase == Phase::Playing) {
            pause();
        } else {
            menus_.open(Menu::Pause);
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
    if (!player_) {
        beginRecording();
        recorder_.command(what, argument);
    }
    perform(what, argument);
}

void Game::beginRecording() {
    if (!recorder_.recording() && !player_) {
        recorder_.begin(SaveFile::toText(state_));
    }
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

bool Game::onTitle() const {
    return state_.phase == Phase::Ready && state_.levelIndex == 0 && state_.score == 0 &&
           state_.lives == kPlayerDefaultLives && !menus_.isOpen() && !screen_.helpVisible && !scores_.entering() &&
           !scores_.showing() && !player_;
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
    stash_ = Stash{state_, screen_.message, randomState(), menus_.current(), menus_.choice()};
    state_ = std::move(*start);
    seedRandom(replay->seed);
    player_.emplace(std::move(*replay));
    menus_.close();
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
    if (!player_) {
        return;
    }
    player_.reset();
    state_ = std::move(stash_->state);
    restoreRandom(stash_->random);
    menus_.open(stash_->menu);
    menus_.setChoice(stash_->menuChoice);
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
        if (player_->finished()) {
            stopPlayback();
            return;
        }
        const PaddleInput input = player_->next([this](Command what, int argument) { perform(what, argument); });
        step(input);
        player_->stepDone();
    }
    if (steps == kMaxStepsPerUpdate) {
        pendingSeconds_ = 0.0;
    }
}

void Game::onMainButton() {
    idleSeconds_ = 0.0;
    if (player_) {
        stopPlayback();
        return;
    }
    if (scores_.entering()) {
        if (visuals_.bannerSeconds() < kBannerHoldSeconds) {
            return;  // probably still meant as a shot
        }
        // A steps along the letters and finishes on the last one; a click finishes.
        if (scores_.cursor() < kInitialsLength - 1) {
            onInitialsKey(GLFW_KEY_RIGHT);
        } else {
            confirmInitials();
        }
        return;
    }
    if (scores_.showing()) {
        closeScores();
        return;
    }
    if (screen_.helpVisible) {
        onKeyPress(GLFW_KEY_H);
        return;
    }
    if (!menus_.isOpen()) {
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
    if (player_) {
        stopPlayback();
        return;
    }
    if (scores_.entering()) {
        onInitialsKey(GLFW_KEY_LEFT);
        return;
    }
    if (scores_.showing()) {
        closeScores();
        return;
    }
    if (screen_.helpVisible || menus_.current() == Menu::Pause || menus_.current() == Menu::Settings) {
        onKeyPress(GLFW_KEY_ESCAPE);
    }
}

void Game::onMouseMove(float x, float y) {
    idleSeconds_ = 0.0;
    if (!menus_.isOpen()) {
        return;
    }
    onMenuResult(menus_.onHover(x, y));
}

void Game::onClick(float x, float y) {
    idleSeconds_ = 0.0;
    if (player_) {
        stopPlayback();
        return;
    }
    if (scores_.entering()) {
        if (visuals_.bannerSeconds() >= kBannerHoldSeconds) {
            confirmInitials();
        }
        return;
    }
    if (menus_.isOpen()) {
        onMenuResult(menus_.onClick(x, y, settings_));
        return;
    }
    onMainButton();
}

bool Game::paddleMoves() const {
    return !player_ && !screen_.helpVisible && !menus_.isOpen() && !scores_.entering() && !scores_.showing() &&
           (state_.phase == Phase::Ready || state_.phase == Phase::LifeLost || state_.phase == Phase::Playing);
}

void Game::update(double seconds, const PaddleInput& input) {
    const bool moved = input.direction != 0.0f || input.targetX != lastTargetX_;
    lastTargetX_ = input.targetX;
    if (moved) {
        idleSeconds_ = 0.0;
    }
    if (player_) {
        if (input.direction != 0.0f) {
            stopPlayback();  // the arrow keys or a stick take over
        } else {
            updatePlayback(seconds);
        }
        return;
    }
    if (screen_.helpVisible || menus_.isOpen() || scores_.showing()) {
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
        if (recorder_.recording()) {
            recorder_.input(input);
        }
        step(input);
        if (!recorder_.recording()) {
            continue;
        }
        if (std::optional<Replay> finished = recorder_.stepDone()) {
            saveReplay(*finished, replayPath_);  // the game ended: the next one is a new recording
        }
    }
    if (steps == kMaxStepsPerUpdate) {
        pendingSeconds_ = 0.0;
    }
    if (state_.score > screen_.bestScore && !player_) {
        screen_.bestScore = state_.score;
        screen_.newBest = true;
    }
}

void Game::endGame() {
    if (player_) {
        return;  // a replayed game over is not the player's
    }
    recorder_.endAfterStep();  // written once the step that ended the game has counted
    screen_.bestScore = std::max(screen_.bestScore, state_.score);
    scores_.offerEntry(state_.score, settings_.initials);
}

void Game::confirmInitials() {
    scores_.confirm(state_.score, state_.levelIndex + 1);
    settings_.initials = scores_.initials();
    settingsFile_.save(settings_);
    playSound(Sound::ExtraLife);
}

void Game::onInitialsKey(int key) {
    switch (scores_.onKey(key)) {
        case ScoreBoard::Key::Changed:
            playSound(Sound::UiHover);
            break;
        case ScoreBoard::Key::Done:
            confirmInitials();
            break;
        case ScoreBoard::Key::Ignored:
            break;
    }
}

void Game::closeScores() {
    const bool fromMenu = scores_.close();
    playSound(Sound::UiClick);
    if (fromMenu) {
        menus_.open(Menu::Pause);
        menus_.setChoice(2);
    }
}

void Game::draw() const {
    view_.draw(state_, visuals_, static_cast<float>(pendingSeconds_ / kStepSeconds));
    const MenuView menu = menus_.view(state_, settings_);
    hud_.draw(state_, screen_, visuals_.bannerSeconds(), menus_.isOpen() ? &menu : nullptr, scores_);
}

}  // namespace btb
