#pragma once

#include "GameState.h"

#include <optional>
#include <string>

namespace btb {

// The saved game and, in its own file next to it, the best score.
class SaveFile {
public:
    // An empty path turns saving off.
    explicit SaveFile(std::string path);

    // Empty if the file is missing or not a valid save.
    std::optional<GameState> load() const;
    // Writes the game in progress, or removes the file if the game is over and there is nothing to resume.
    void save(const GameState& state) const;

    // 0 if there is none yet.
    int loadBestScore() const;
    void saveBestScore(int score) const;

private:
    std::string path_;
    std::string bestScorePath_;  // empty when saving is off
};

}  // namespace btb
