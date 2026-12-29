#include "game/ScoreBoard.h"

#include <GLFW/glfw3.h>
#include <algorithm>

namespace btb {

ScoreBoard::ScoreBoard(const std::string& savePath) : file_(savePath), table_(file_.load()) {}

bool ScoreBoard::offerEntry(int score, const std::string& initials) {
    if (!qualifies(table_, score)) {
        return false;
    }
    entering_ = true;
    initials_ = initials;
    cursor_ = 0;
    return true;
}

ScoreBoard::Key ScoreBoard::onKey(int key) {
    char& letter = initials_[cursor_];
    if (key >= GLFW_KEY_A && key <= GLFW_KEY_Z) {
        letter = static_cast<char>('A' + (key - GLFW_KEY_A));
        cursor_ = std::min(cursor_ + 1, kInitialsLength - 1);
        return Key::Changed;
    }
    switch (key) {
        case GLFW_KEY_UP:
            letter = letter >= 'Z' ? 'A' : static_cast<char>(letter + 1);
            return Key::Changed;
        case GLFW_KEY_DOWN:
            letter = letter <= 'A' ? 'Z' : static_cast<char>(letter - 1);
            return Key::Changed;
        case GLFW_KEY_LEFT:
        case GLFW_KEY_BACKSPACE:
            cursor_ = std::max(cursor_ - 1, 0);
            return Key::Changed;
        case GLFW_KEY_RIGHT:
            cursor_ = std::min(cursor_ + 1, kInitialsLength - 1);
            return Key::Changed;
        case GLFW_KEY_ENTER:
        case GLFW_KEY_KP_ENTER:
        case GLFW_KEY_ESCAPE:  // keeps the score with the initials shown, rather than losing it
            return Key::Done;
    }
    return Key::Ignored;
}

void ScoreBoard::confirm(int score, int level) {
    highlight_ = insertHighScore(table_, {score, level, initials_, today()});
    file_.save(table_);
    entering_ = false;
    showing_ = true;
    fromMenu_ = false;
}

void ScoreBoard::showFromMenu() {
    showing_ = true;
    highlight_ = -1;
    fromMenu_ = true;
}

bool ScoreBoard::close() {
    showing_ = false;
    highlight_ = -1;
    return fromMenu_;
}

}  // namespace btb
