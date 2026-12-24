#pragma once

#include "game/GameState.h"
#include "game/HighScores.h"
#include "game/Settings.h"
#include "graphics/Art.h"

#include <string>
#include <utility>
#include <vector>

namespace btb {

// The menus shown over the frozen game.
enum class Menu {
    None,
    Start,     // continue or new game, when the program opens with a saved game
    Pause,     // resume, restart the level, settings or quit, on Esc or Enter during play
    Settings,  // volumes and fullscreen
};

// One line of a menu: a button, or a setting with its value.
struct MenuItem {
    MenuItem(std::string label, std::string value = {}, int level = -1)
        : label(std::move(label)), value(std::move(value)), level(level) {}

    std::string label;
    std::string value;  // shown on the right for a setting; empty for a button
    int level;          // 0 .. Settings::kMaxVolume for a slider, drawn as a bar; -1 otherwise
};

// What a menu shows; the game fills it in for the open menu.
struct MenuView {
    std::string title;
    std::string note;
    std::vector<MenuItem> items;
    int choice = 0;
    std::string hint;
};

// What is shown over the field besides the game itself.
struct Screen {
    std::string message;
    bool helpVisible = false;
    Menu menu = Menu::None;  // freezes the game like the help does
    int menuChoice = 0;      // 0 is the first one, which never loses anything
    Menu menuBehindSettings = Menu::Pause;  // where Back in the settings goes

    // After a game that made the high score table: the initials being entered, then the table.
    bool enteringInitials = false;
    std::string initials;
    int initialsCursor = 0;
    bool showingScores = false;
    int highlightRank = -1;           // the entry just made, or -1
    bool scoresFromMenu = false;      // the pause menu opened the table, and gets it back when it closes
    std::vector<HighScore> highScores;
    std::string replayLabel;  // "DEMO" or "REPLAY" while one plays; empty otherwise
    int bestScore = 0;       // includes the game in progress
    bool newBest = false;    // the game in progress has beaten the best score from before it
    int levelCount = 0;
};

// Draws the score panels, messages, menus and help.
class Hud {
public:
    // Keeps a reference to `art`.
    explicit Hud(const Art& art) : art_(art) {}

    // The item of a menu of `count` items at a point on the field, or -1.
    static int menuChoiceAt(int count, float x, float y);
    // Where the bar of a slider item is, to turn a click into a level.
    static gfx::Rect menuSlider(int count, int item);

    // `bannerSeconds` is the time since the current message appeared. `menu` is the open menu, if any.
    void draw(const GameState& state, const Screen& screen, float bannerSeconds, const MenuView* menu) const;

private:
    void drawMessage(const std::string& text) const;
    void drawBanner(const std::string& text, float bannerSeconds) const;
    void drawPanels(const GameState& state, const Screen& screen) const;
    void drawHelp() const;
    void drawMenu(const MenuView& menu) const;
    void drawInitials(const GameState& state, const Screen& screen) const;
    void drawHighScores(const Screen& screen) const;

    const Art& art_;
};

}  // namespace btb
