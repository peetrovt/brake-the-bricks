#pragma once

#include "game/HighScores.h"

#include <string>
#include <vector>

namespace btb {

// The high score table and its two screens: entering initials after a game that makes the table, then the table.
class ScoreBoard {
public:
    // Loads scores.txt next to `savePath`; an empty path keeps the table in memory only.
    explicit ScoreBoard(const std::string& savePath);

    const std::vector<HighScore>& table() const { return table_; }
    int best() const { return table_.empty() ? 0 : table_.front().score; }

    bool entering() const { return entering_; }
    const std::string& initials() const { return initials_; }
    int cursor() const { return cursor_; }
    // Starts entering initials, offering `initials`, if `score` makes the table. Returns whether it did.
    bool offerEntry(int score, const std::string& initials);

    enum class Key {
        Ignored,
        Changed,  // a letter or the cursor moved
        Done,     // Enter or Esc: call confirm()
    };
    // Typing a letter, Up / Down to change it, Left / Right / Backspace to move. `key` is a GLFW key code.
    Key onKey(int key);
    // Puts the entry in the table with the initials shown, writes scores.txt and shows the table with it.
    void confirm(int score, int level);

    bool showing() const { return showing_; }
    int highlight() const { return highlight_; }  // the entry just made, or -1
    // Shows the table from the pause menu, which close() reports so the menu can come back.
    void showFromMenu();
    // Returns whether the pause menu opened the table.
    bool close();

private:
    HighScoreFile file_;
    std::vector<HighScore> table_;
    bool entering_ = false;
    std::string initials_;
    int cursor_ = 0;
    bool showing_ = false;
    int highlight_ = -1;
    bool fromMenu_ = false;
};

}  // namespace btb
