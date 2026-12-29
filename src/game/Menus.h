#pragma once

#include "game/GameState.h"
#include "game/Settings.h"
#include "view/Hud.h"

namespace btb {

// What the player chose in a menu, for the game to carry out. Moving between items and between the pause and
// settings menus is handled by Menus itself.
enum class MenuAction {
    None,
    Continue,       // start menu: carry on with the saved game
    NewGame,        // start menu
    Resume,         // pause menu, or Esc in it
    Restart,        // pause menu: restart the level
    ShowScores,     // pause menu: the high score table
    WatchReplay,    // pause menu: watch the last game
    Quit,           // pause menu, or Esc in the start menu
    ChangeSetting,  // settings menu: see MenuResult
};

struct MenuResult {
    bool click = false;  // play the click sound first
    bool hover = false;  // play the hover sound: the choice moved
    MenuAction action = MenuAction::None;
    // For ChangeSetting: item 0 is the music volume, 1 the sound volume, 2 fullscreen; `step` is added to a volume,
    // and `wrap` takes it past the top back to 0.
    int item = 0;
    int step = 0;
    bool wrap = false;
};

// The start, pause and settings menus: which one is open, the item chosen, and what keys and clicks do in them.
class Menus {
public:
    bool isOpen() const { return menu_ != Menu::None; }
    Menu current() const { return menu_; }
    int choice() const { return choice_; }
    // Opens on the first item, so pressing Enter by habit neither quits nor drops the saved game.
    void open(Menu menu);
    void close() { menu_ = Menu::None; }
    void setChoice(int choice) { choice_ = choice; }

    // What the open menu shows. The start menu describes `state`, the saved game; the settings menu shows `settings`.
    MenuView view(const GameState& state, const Settings& settings) const;

    // `key` is a GLFW key code.
    MenuResult onKey(int key);
    MenuResult onHover(float x, float y);
    // A click on an item chooses it; on a volume bar it sets the volume to where it was clicked.
    MenuResult onClick(float x, float y, const Settings& settings);

private:
    int itemCount() const;
    MenuResult choose();
    // Back from the settings to the menu they were opened from, on their Settings item.
    void leaveSettings();

    Menu menu_ = Menu::None;
    int choice_ = 0;
    Menu behindSettings_ = Menu::Pause;
};

}  // namespace btb
