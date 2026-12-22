#pragma once

#include "objects/Brick.h"

#include <string>
#include <vector>

namespace btb {

// A level as designed in one of the assets/levels/*.json files.
struct Level {
    static constexpr int kMaxColumns = 13;  // the width of the field
    static constexpr int kMaxRows = 10;     // more would reach the on-screen messages

    std::string name;
    float ballSpeed;                // pixels per second
    std::vector<std::string> rows;  // top to bottom, one character per cell; each row is centred
};

// Reads every .json file in `dir`, in file name order.
// Throws std::runtime_error, naming the file and what is wrong, if there are none or one is not a valid level.
std::vector<Level> loadLevels(const std::string& dir);

// The level described by `text`; `fileName` is only for error messages. Throws std::runtime_error.
Level parseLevel(const std::string& text, const std::string& fileName);

// Lays out the level's bricks. The same level always gives the same bricks.
std::vector<Brick> buildLevel(const Level& level);

}  // namespace btb
