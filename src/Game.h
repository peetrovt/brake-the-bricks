#pragma once

#include "Art.h"
#include "Audio.h"
#include "GameConstants.h"
#include "GameState.h"
#include "SaveFile.h"
#include "Visuals.h"

#include <array>
#include <string>
#include <vector>

namespace btb {

class Game {
public:
    // Loads the art from `dataDir` (the folder holding assets ); the OpenGL context must be current.
    // Throws std::runtime_error if an image is missing.
    // If a game was saved at `savePath`, a menu offers to continue it or start a new one; an empty path turns
    // saving off.
    Game(const std::string& dataDir, std::string savePath);
    Game(const Game&) = delete;  // the parts below refer to each other
    Game& operator=(const Game&) = delete;

    // Writes the game in progress to the save file, or removes the file when there is nothing to resume.
    // Also writes the best score, which is kept in its own file next to the save.
    void save() const;

    // `key` is a GLFW key code.
    void onKeyPress(int key);
    // Pauses the game if it is being played (and saves it); does nothing otherwise.
    void pause();
    // Advances the game by `seconds` of real time. `moveDirection` is -1, 0 or 1 from the arrow keys held.
    void update(double seconds, int moveDirection);
    void draw() const;
    // True once the player has chosen Quit in the menu that Esc opens.
    bool quitRequested() const { return quitRequested_; }

private:
    // In the order of kSoundFiles in Game.cpp.
    enum class Sound {
        PaddleHit, WallBounce, BrickHit1, BrickHit2, BrickHit3, BrickBreak1, BrickBreak2, BrickBreak3, GoldBrickHit,
        BallLaunch, PowerUpSpawn, PowerUpCollect, PowerDownCurse, ExtraLife, Combo, LifeLost, LevelComplete, GameOver,
        UiClick, UiHover, UiPause, UiStoneDoor, AmbientLoop, LaserShot,
    };
    static constexpr int kSoundCount = 24;

    // Two choices over the frozen game.
    enum class Menu {
        None,
        Start,  // continue or new game, when the program opens with a saved game
        Quit,   // resume or quit, on Esc
    };

    // Returns false, leaving the game as it was, if the file is missing or not a valid save.
    bool load();

    // Back to the first level with no score, waiting for Enter.
    void newGame();
    void startLevel();
    // Clears power-ups and puts a single ball on a normal-sized paddle.
    void resetPaddleAndBall();
    void launch();
    void step(int moveDirection);
    void moveBalls(float seconds);
    void moveLasers(float seconds);
    void movePowerUps(float seconds);
    void updateEffects(float seconds);
    // Damages brick `index`, plays its animations and returns true if it was destroyed (and removed).
    // (fromX, fromY) is where the blow came from, outside the brick.
    bool hitBrick(size_t index, bool smash, float fromX, float fromY);
    void fire();
    // Returns true if any ball was stuck to the paddle.
    bool releaseStuckBalls();
    void loseLife();
    void applyPowerUp(const PowerUp& powerUp);
    void showMessage(Phase phase, const std::string& message);
    // `x` is where on the field it happens, for the stereo position.
    void playSound(Sound sound, float x = kFieldWidth * 0.5f, float volume = 1.0f);
    // One of three numbered variants at random, so repeated hits do not sound mechanical.
    void playVariant(Sound first, float x, float volume = 1.0f);

    float ballSpeed() const;
    bool levelCleared() const;

    void drawTorches() const;
    void drawBrick(const Brick& brick) const;
    void drawBall(const Ball& ball) const;
    // Remembers where the paddle and balls are, so draw() can place them between this and the next step.
    void rememberPositions();
    void drawMessage(const std::string& text) const;
    void drawBanner(const std::string& text) const;
    void drawHud() const;
    void drawHelp() const;
    void drawMenu() const;
    void openMenu(Menu menu);
    void onMenuKey(int key);
    void chooseFromMenu();

    audio::Mixer mixer_;
    std::array<int, kSoundCount> sounds_{};  // clip ids, -1 if the file could not be loaded

    Art art_;
    Visuals visuals_;
    GameState state_;
    int trailSteps_ = 0;

    SaveFile saveFile_;
    std::string message_;
    bool helpVisible_ = false;
    Menu menu_ = Menu::None;  // freezes the game like the help does
    int menuChoice_ = 0;      // 0 is the first one, which never loses anything
    bool quitRequested_ = false;
    double pendingSeconds_ = 0.0;  // real time not yet turned into game steps
    int bestScore_ = 0;     // includes the game in progress
    bool newBest_ = false;  // the game in progress has beaten the best score from before it
};

}  // namespace btb
