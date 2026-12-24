#pragma once

#include "game/GameState.h"

#include <optional>
#include <string>

namespace btb {

// The saved game.
class SaveFile {
public:
    // An empty path turns saving off.
    explicit SaveFile(std::string path);

    // Empty if the file is missing or not a valid save for a game of `levelCount` levels (plus endless rounds).
    std::optional<GameState> load(int levelCount) const;
    // Writes the game in progress, or removes the file after a game over, when there is nothing to resume.
    void save(const GameState& state) const;

private:
    std::string path_;
};

}  // namespace btb
