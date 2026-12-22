#pragma once

#include "game/GameState.h"
#include "graphics/Art.h"

#include <string>

namespace btb {

// Two choices over the frozen game.
enum class Menu {
    None,
    Start,  // continue or new game, when the program opens with a saved game
    Quit,   // resume or quit, on Esc
};

// What is shown over the field besides the game itself.
struct Screen {
    std::string message;
    bool helpVisible = false;
    Menu menu = Menu::None;  // freezes the game like the help does
    int menuChoice = 0;      // 0 is the first one, which never loses anything
    int bestScore = 0;       // includes the game in progress
    bool newBest = false;    // the game in progress has beaten the best score from before it
    int levelCount = 0;
};

// Draws the score panels, messages, menus and help.
class Hud {
public:
    // Keeps a reference to `art`.
    explicit Hud(const Art& art) : art_(art) {}

    // The menu choice at a point on the field, or -1.
    static int menuChoiceAt(float x, float y);

    // `bannerSeconds` is the time since the current message appeared.
    void draw(const GameState& state, const Screen& screen, float bannerSeconds) const;

private:
    void drawMessage(const std::string& text) const;
    void drawBanner(const std::string& text, float bannerSeconds) const;
    void drawPanels(const GameState& state, const Screen& screen) const;
    void drawHelp() const;
    void drawMenu(const GameState& state, const Screen& screen) const;

    const Art& art_;
};

}  // namespace btb
