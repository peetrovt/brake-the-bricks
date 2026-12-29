#include "game/Menus.h"

#include <GLFW/glfw3.h>
#include <algorithm>
#include <cmath>
#include <string>

namespace btb {
namespace {

// Pause menu items.
constexpr int kPauseScores = 2;
constexpr int kPauseWatch = 3;
constexpr int kPauseSettings = 4;
// Settings menu items.
constexpr int kSettingsVolumes = 2;  // music and sound come first
constexpr int kSettingsBack = 3;

}  // namespace

void Menus::open(Menu menu) {
    menu_ = menu;
    choice_ = 0;
}

int Menus::itemCount() const {
    switch (menu_) {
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

MenuView Menus::view(const GameState& state, const Settings& settings) const {
    MenuView view;
    view.choice = choice_;
    switch (menu_) {
        case Menu::Start:
            view.title = "Welcome back";
            view.note = "Saved game: level " + std::to_string(state.levelIndex + 1) + ", score " +
                        std::to_string(state.score) + ", lives " + std::to_string(state.lives);
            view.items = {{"Continue"}, {"New game"}};
            view.hint = "Up / Down - Choose    Enter - Confirm    Esc - Quit";
            break;
        case Menu::Pause:
            view.title = "Paused";
            if (state.phase != Phase::GameOver) {
                view.note = "Quitting saves your game.";
            }
            view.items = {{"Resume"}, {"Restart level"}, {"High scores"}, {"Watch last game"}, {"Settings"}, {"Quit"}};
            view.hint = "Up / Down - Choose    Enter - Confirm    Esc - Resume";
            break;
        case Menu::Settings:
            view.title = "Settings";
            view.note = "M mutes everything at any time.";
            view.items = {{"Music", "", settings.musicVolume},
                          {"Sound", "", settings.soundVolume},
                          {"Fullscreen", settings.fullscreen ? "On" : "Off"},
                          {"Back"}};
            view.hint = "Up / Down - Choose    Left / Right - Change    Esc - Back";
            break;
        case Menu::None:
            break;
    }
    return view;
}

MenuResult Menus::onKey(int key) {
    const int count = itemCount();
    MenuResult result;
    switch (key) {
        case GLFW_KEY_ESCAPE:
            result.click = true;
            if (menu_ == Menu::Start) {
                result.action = MenuAction::Quit;  // nothing has been played yet, and the saved game stays
            } else if (menu_ == Menu::Settings) {
                leaveSettings();
            } else {
                result.action = MenuAction::Resume;
            }
            break;
        case GLFW_KEY_UP:
            choice_ = (choice_ + count - 1) % count;
            result.hover = true;
            break;
        case GLFW_KEY_DOWN:
        case GLFW_KEY_TAB:
            choice_ = (choice_ + 1) % count;
            result.hover = true;
            break;
        case GLFW_KEY_LEFT:
        case GLFW_KEY_RIGHT:
            if (menu_ == Menu::Settings) {
                result.action = MenuAction::ChangeSetting;
                result.item = choice_;
                result.step = key == GLFW_KEY_RIGHT ? 1 : -1;
            }
            break;
        case GLFW_KEY_ENTER:
        case GLFW_KEY_KP_ENTER:
        case GLFW_KEY_SPACE:
            result = choose();
            result.click = true;
            break;
    }
    return result;
}

MenuResult Menus::onHover(float x, float y) {
    MenuResult result;
    const int choice = Hud::menuChoiceAt(itemCount(), x, y);
    if (choice != -1 && choice != choice_) {
        choice_ = choice;
        result.hover = true;
    }
    return result;
}

MenuResult Menus::onClick(float x, float y, const Settings& settings) {
    const int count = itemCount();
    const int choice = Hud::menuChoiceAt(count, x, y);
    if (choice == -1) {
        return {};
    }
    choice_ = choice;
    if (menu_ == Menu::Settings && choice < kSettingsVolumes) {
        // On a volume bar: the level where it was clicked.
        const gfx::Rect bar = Hud::menuSlider(count, choice);
        const int level = static_cast<int>(std::lround((x - bar.x) / bar.w * Settings::kMaxVolume));
        const int volume = choice == 0 ? settings.musicVolume : settings.soundVolume;
        MenuResult result;
        result.action = MenuAction::ChangeSetting;
        result.item = choice;
        result.step = std::clamp(level, 0, Settings::kMaxVolume) - volume;
        return result;
    }
    return onKey(GLFW_KEY_ENTER);
}

MenuResult Menus::choose() {
    MenuResult result;
    switch (menu_) {
        case Menu::Start:
            result.action = choice_ == 1 ? MenuAction::NewGame : MenuAction::Continue;
            break;
        case Menu::Pause:
            switch (choice_) {
                case 0:
                    result.action = MenuAction::Resume;
                    break;
                case 1:
                    result.action = MenuAction::Restart;
                    break;
                case kPauseScores:
                    result.action = MenuAction::ShowScores;
                    break;
                case kPauseWatch:
                    result.action = MenuAction::WatchReplay;
                    break;
                case kPauseSettings:
                    behindSettings_ = Menu::Pause;
                    open(Menu::Settings);
                    break;
                default:
                    result.action = MenuAction::Quit;
                    break;
            }
            break;
        case Menu::Settings:
            if (choice_ == kSettingsBack) {
                leaveSettings();
            } else {
                // Enter steps a volume up and round, so a gamepad's A is enough.
                result.action = MenuAction::ChangeSetting;
                result.item = choice_;
                result.step = 1;
                result.wrap = true;
            }
            break;
        case Menu::None:
            break;
    }
    return result;
}

void Menus::leaveSettings() {
    open(behindSettings_);
    choice_ = kPauseSettings;
}

}  // namespace btb
