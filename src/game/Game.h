#pragma once

#include "audio/Audio.h"
#include "core/GameConstants.h"
#include "core/Random.h"
#include "game/GameState.h"
#include "game/HighScores.h"
#include "game/Level.h"
#include "game/Replay.h"
#include "game/SaveFile.h"
#include "game/Settings.h"
#include "graphics/Art.h"
#include "view/Hud.h"
#include "view/View.h"
#include "view/Visuals.h"

#include <array>
#include <optional>
#include <string>
#include <vector>

namespace btb {

// How the player is moving the paddle.
struct PaddleInput {
    float direction = 0.0f;        // -1 (left) to 1 (right), from the arrow keys or a gamepad
    std::optional<float> targetX;  // where the mouse wants the paddle's centre; used while direction is 0
};

class Game {
public:
    // Loads the art from `dataDir` (the folder holding assets ); the OpenGL context must be current.
    // The levels come from assets/levels. Throws std::runtime_error if an image is missing or a level is not valid.
    // If a game was saved at `savePath`, a menu offers to continue it or start a new one; an empty path turns
    // saving off.
    Game(const std::string& dataDir, std::string savePath);
    Game(const Game&) = delete;  // the parts below refer to each other
    Game& operator=(const Game&) = delete;

    // Writes the game in progress to the save file, or removes the file when there is nothing to resume.
    // A high score whose initials are still being entered is kept with them as they are.
    void save();

    // `key` is a GLFW key code.
    void onKeyPress(int key);
    // The left mouse button and a gamepad's A: confirms in a menu, launches or fires during play and
    // otherwise carries on, like Enter.
    void onMainButton();
    // A gamepad's B: closes the help or the quit menu.
    void onBackButton();
    // Positions on the field, in its pixels.
    void onMouseMove(float x, float y);
    void onClick(float x, float y);
    // Pauses the game if it is being played (and saves it), with the pause menu open; does nothing otherwise.
    void pause();
    // Advances the game by `seconds` of real time.
    void update(double seconds, const PaddleInput& input);
    void draw() const;
    // True once the player has chosen Quit in the pause menu (or Esc in the start menu).
    bool quitRequested() const { return quitRequested_; }
    // Whether the window should fill the screen; F11 and the settings menu change it.
    bool fullscreen() const { return settings_.fullscreen; }
    void toggleFullscreen();
    // A menu, the initials of a high score or the high score table is up: directions choose rather than move.
    bool menuOpen() const { return screen_.menu != Menu::None || screen_.enteringInitials || screen_.showingScores; }
    // Whether the player can move the paddle now.
    bool paddleMoves() const;

private:
    // In the order of kSoundFiles in Game.cpp.
    enum class Sound {
        PaddleHit, WallBounce, BrickHit1, BrickHit2, BrickHit3, BrickBreak1, BrickBreak2, BrickBreak3, GoldBrickHit,
        BallLaunch, PowerUpSpawn, PowerUpCollect, PowerDownCurse, ExtraLife, Combo, LifeLost, LevelComplete, GameOver,
        UiClick, UiHover, UiPause, UiStoneDoor, AmbientLoop, LaserShot,
    };
    static constexpr int kSoundCount = 24;

    // Returns false, leaving the game as it was, if the file is missing or not a valid save.
    bool load();

    // Back to the first level with no score, waiting for Enter.
    void newGame();
    void startLevel();
    // Clears power-ups and puts a single ball on a normal-sized paddle.
    void resetPaddleAndBall();
    void launch();
    void step(const PaddleInput& input);
    void movePaddle(const PaddleInput& input, float seconds);
    // Slides the moving bricks, turning them back at the walls and at other bricks.
    void moveBricks(float seconds);
    // Mends a crack of each healing brick that has been left alone long enough.
    void healBricks(float seconds);
    void moveBalls(float seconds);
    void moveLasers(float seconds);
    // Never a Multiball while there are several balls or another Multiball is falling.
    void dropRandomPowerUp(float x, float y);
    void movePowerUps(float seconds);
    void updateEffects(float seconds);
    // Damages brick `index`, plays its animations and returns true if it was destroyed (and removed).
    // (fromX, fromY) is where the blow came from, outside the brick.
    bool hitBrick(size_t index, bool smash, float fromX, float fromY);
    // Smashes every breakable brick touching `area`, the reach of an explosive brick that broke there.
    void explode(const Rect& area);
    // Turns the level's obsidian into open obsidian, once its last key brick is broken.
    void unlockObsidian();
    // Space during play: launches the balls a sticky paddle holds, if any, and otherwise shoots the laser.
    void fire();
    // Returns true if any ball was stuck to the paddle.
    bool releaseStuckBalls();
    void loseLife();
    // After a game over or the last level: asks for initials if the score makes the table.
    void endGame();
    void confirmInitials();
    void onInitialsKey(int key);
    void closeScores();
    void applyPowerUp(const PowerUp& powerUp);
    void showMessage(Phase phase, const std::string& message);
    // `x` is where on the field it happens, for the stereo position.
    void playSound(Sound sound, float x = kFieldWidth * 0.5f, float volume = 1.0f);
    // One of three numbered variants at random, so repeated hits do not sound mechanical.
    void playVariant(Sound first, float x, float volume = 1.0f);

    float ballSpeed() const;
    bool levelCleared() const;
    // Past the last level: endless mode.
    bool endless() const;
    // The level being played: from the files, or the endless round's random one.
    Level currentLevel() const;
    // "Level 3", or "Endless 2" in endless mode.
    std::string levelName() const;

    // Remembers where the paddle and balls are, so draw() can place them between this and the next step.
    void rememberPositions();
    // Shortcuts for testing, only in debug builds.
    static bool isDebugKey(int key);
    void onDebugKey(int key);
    // Does what the player asked and records it in the replay.
    void command(Command what, int argument = 0);
    void perform(Command what, int argument);
    // A recording starts with the first command of a game, or its first step in play (a game resumed mid-play): its
    // state then and a fresh random seed.
    void beginRecording();
    void recordInput(const PaddleInput& input);
    // The first level, waiting for the first launch of a new game, with nothing open: where the demo runs.
    bool onTitle() const;
    // Plays the last recorded game, or the bundled demo if there is none (or, for the demo, it is short), over the
    // player's own game, which comes back when it ends or a key is pressed. Returns false if there is nothing to play.
    bool startPlayback(bool demo);
    void stopPlayback();
    void updatePlayback(double seconds);
    // The banner or message for the phase a loaded game or a replay starts in.
    void showPhaseMessage();
    void openMenu(Menu menu);
    int menuItemCount() const;
    MenuView menuView() const;
    void onMenuKey(int key);
    void chooseFromMenu();
    // Closes the menu, carrying on with the game if it was paused.
    void resume();
    // Back to the start of the level, with the score it started with.
    void restartLevel();
    // Item 0 is the music volume, 1 the sound volume, 2 fullscreen. `wrap` takes a volume past the top back to 0.
    void changeSetting(int item, int step, bool wrap);
    // Sets the volumes and writes settings.txt.
    void applySettings();

    audio::Mixer mixer_;
    std::array<int, kSoundCount> sounds_{};  // clip ids, -1 if the file could not be loaded

    Art art_;
    Visuals visuals_;
    View view_;
    Hud hud_;
    std::vector<Level> levels_;
    GameState state_;
    int trailSteps_ = 0;

    SaveFile saveFile_;
    SettingsFile settingsFile_;
    Settings settings_;
    HighScoreFile highScoreFile_;
    Screen screen_;
    bool quitRequested_ = false;

    // The game being recorded, from its first step; written to replay.txt when it ends and whenever it is saved.
    std::optional<Replay> recording_;
    long recordedSteps_ = 0;
    bool recordingEnds_ = false;  // the game ended during this step
    std::string replayPath_;  // empty when saving is off
    std::string demoPath_;    // the bundled demo

    struct Playback {
        Replay replay;
        long step = 0;
        size_t nextInput = 0;
        size_t nextEvent = 0;
        PaddleInput input;
    };
    std::optional<Playback> playback_;
    // The player's game, put aside while a replay plays.
    struct Stash {
        GameState state;
        std::string message;
        std::mt19937 random;
        Menu menu;
        int menuChoice;
    };
    std::optional<Stash> stash_;
    double idleSeconds_ = 0.0;               // on the title screen, towards the demo
    std::optional<float> lastTargetX_;       // to notice the mouse moving the paddle
    double pendingSeconds_ = 0.0;  // real time not yet turned into game steps
};

}  // namespace btb
