#include "game/Level.h"

#include "core/GameConstants.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <nlohmann/json.hpp>
#include <optional>
#include <random>
#include <sstream>
#include <stdexcept>

namespace btb {
namespace {

constexpr float kTop = 180.0f;
constexpr float kMinBallSpeed = 200.0f;
constexpr float kMaxBallSpeed = 2000.0f;
constexpr char kEmpty = '.';

// Endless mode: what rises each round, and where it stops.
constexpr float kEndlessSpeedStep = 30.0f;
constexpr float kEndlessMaxSpeed = 1400.0f;
constexpr int kEndlessToughPercent = 45;  // round 1; the last level's share
constexpr int kEndlessToughStep = 4;
constexpr int kEndlessMaxToughPercent = 85;
constexpr int kEndlessObsidianPercent = 4;
constexpr int kEndlessMaxObsidianPercent = 12;

// The brick a cell stands for, or nothing for an empty cell or an unknown character.
std::optional<BrickType> brickTypeOf(char cell) {
    switch (cell) {
        case 'S': return BrickType::Sandstone;
        case 'L': return BrickType::Limestone;
        case 'G': return BrickType::Granite;
        case 'J': return BrickType::Jade;
        case '$': return BrickType::Gold;
        case '#': return BrickType::Obsidian;
        case 'X': return BrickType::Explosive;
        case '<':
        case '>': return BrickType::Moving;
        case 'H': return BrickType::Healing;
        case 'K': return BrickType::Key;
        default: return std::nullopt;
    }
}

}  // namespace

Level parseLevel(const std::string& text, const std::string& fileName) {
    auto fail = [&](const std::string& message) {
        return std::runtime_error("Level " + fileName + ": " + message);
    };

    nlohmann::json root;
    try {
        root = nlohmann::json::parse(text);
    } catch (const nlohmann::json::parse_error& error) {
        // what() starts with an id such as "[json.exception.parse_error.101] "; the rest gives the line and column.
        std::string message = error.what();
        message.erase(0, message.find("] ") == std::string::npos ? 0 : message.find("] ") + 2);
        throw fail(message);
    }
    if (!root.is_object()) {
        throw fail("expected { } around the level");
    }

    Level level{std::filesystem::path(fileName).stem().string(), 0.0f, {}};
    for (const auto& [key, value] : root.items()) {
        if (key == "name") {
            if (!value.is_string()) {
                throw fail("\"name\" must be text in quotes");
            }
            level.name = value.get<std::string>();
        } else if (key == "ballSpeed") {
            if (!value.is_number() || value.get<double>() < kMinBallSpeed || value.get<double>() > kMaxBallSpeed) {
                throw fail("\"ballSpeed\" must be a number from 200 to 2000");
            }
            level.ballSpeed = value.get<float>();
        } else if (key == "bricks") {
            if (!value.is_array() || value.empty() || value.size() > static_cast<size_t>(Level::kMaxRows)) {
                throw fail("\"bricks\" must be a list of 1 to 10 rows");
            }
            for (size_t i = 0; i < value.size(); ++i) {
                const std::string where = "row " + std::to_string(i + 1) + " of \"bricks\"";
                if (!value[i].is_string()) {
                    throw fail(where + " must be text in quotes");
                }
                const std::string row = value[i].get<std::string>();
                if (row.size() > static_cast<size_t>(Level::kMaxColumns)) {
                    throw fail(where + " has more than 13 cells");
                }
                for (char cell : row) {
                    if (cell != kEmpty && !brickTypeOf(cell)) {
                        throw fail(where + std::string(": unknown cell '") + cell + "', use S L G J $ # X < > H K or .");
                    }
                }
                level.rows.push_back(row);
            }
        } else {
            throw fail("unknown setting \"" + key + "\": use name, ballSpeed and bricks");
        }
    }
    if (!root.contains("ballSpeed")) {
        throw fail("\"ballSpeed\" is missing");
    }
    if (!root.contains("bricks")) {
        throw fail("\"bricks\" is missing");
    }
    const bool breakable = std::any_of(level.rows.begin(), level.rows.end(), [](const std::string& row) {
        return std::any_of(row.begin(), row.end(), [](char cell) {
            const std::optional<BrickType> type = brickTypeOf(cell);
            return type && *type != BrickType::Obsidian;
        });
    });
    if (!breakable) {
        throw fail("the level needs at least one brick that breaks");
    }
    return level;
}

std::vector<Level> loadLevels(const std::string& dir) {
    std::vector<std::filesystem::path> files;
    std::error_code error;
    for (const auto& entry : std::filesystem::directory_iterator(dir, error)) {
        if (entry.is_regular_file() && entry.path().extension() == ".json") {
            files.push_back(entry.path());
        }
    }
    std::sort(files.begin(), files.end());
    if (files.empty()) {
        throw std::runtime_error("No levels found: " + dir + " has no .json files.");
    }

    std::vector<Level> levels;
    for (const std::filesystem::path& file : files) {
        std::ifstream in(file, std::ios::binary);
        std::ostringstream text;
        text << in.rdbuf();
        if (!in) {
            throw std::runtime_error("Could not read level " + file.string());
        }
        levels.push_back(parseLevel(text.str(), file.filename().string()));
    }
    return levels;
}

Level endlessLevel(unsigned seed, int round, float lastSpeed) {
    // The engine's raw numbers with %, not std::uniform_int_distribution, so a seed gives the same level everywhere.
    std::mt19937 engine(seed);
    auto roll = [&](int bound) { return static_cast<int>(engine() % static_cast<unsigned>(bound)); };

    const int tough = std::min(kEndlessToughPercent + kEndlessToughStep * (round - 1), kEndlessMaxToughPercent);
    const int obsidian = std::min(kEndlessObsidianPercent + round - 1, kEndlessMaxObsidianPercent);
    // The same chances the levels had before they were designed, plus the newer bricks as the rounds go on.
    auto cell = [&]() -> char {
        if (roll(100) < obsidian) {
            return '#';
        }
        const int special = roll(100);
        if (special < 12) {
            return 'J';
        }
        if (special < 17) {
            return '$';
        }
        if (special < 21) {
            return 'X';
        }
        if (round >= 2 && special < 25) {
            return 'H';
        }
        if (roll(100) >= tough) {
            return 'S';
        }
        return roll(100) < tough / 2 ? 'G' : 'L';
    };

    Level level{"Endless " + std::to_string(round), std::min(lastSpeed + kEndlessSpeedStep * round, kEndlessMaxSpeed), {}};
    const int rows = 6 + roll(5);  // 6 to 10
    int length = 5 + roll(9);      // 5 to 13 bricks in the first row
    bool hasObsidian = false;
    for (int row = 0; row < rows; ++row) {
        if (row > 0 && round >= 2 && roll(100) < 12) {
            level.rows.push_back(">...........<");  // a lane of moving bricks
            continue;
        }
        if (row > 0 && roll(100) < 8) {
            level.rows.push_back("");  // a gap
            continue;
        }
        // The left half, mirrored; an odd length has a middle brick of its own.
        std::string half;
        for (int i = 0; i < (length + 1) / 2; ++i) {
            half += cell();
        }
        std::string line = half;
        for (int i = length / 2 - 1; i >= 0; --i) {
            line += half[static_cast<size_t>(i)];
        }
        hasObsidian = hasObsidian || line.find('#') != std::string::npos;
        level.rows.push_back(line);
        length = std::clamp(length + roll(5) - 2, 1, Level::kMaxColumns);  // the shape wanders by up to two bricks a row
    }
    // From round 3, obsidian comes with a pair of keys in the top row.
    if (hasObsidian && round >= 3 && level.rows.front().size() >= 2) {
        std::string& top = level.rows.front();
        top.front() = 'K';
        top.back() = 'K';
    }
    return level;
}

std::string levelLabel(int level, int levelCount) {
    return level > levelCount ? "Endless " + std::to_string(level - levelCount) : "Level " + std::to_string(level);
}

std::vector<Brick> buildLevel(const Level& level) {
    std::vector<Brick> bricks;
    float y = kTop;
    for (size_t row = 0; row < level.rows.size(); ++row) {
        const std::string& cells = level.rows[row];
        const float x = (kFieldWidth - cells.size() * Brick::kWidth) * 0.5f;
        for (size_t column = 0; column < cells.size(); ++column) {
            if (const std::optional<BrickType> type = brickTypeOf(cells[column])) {
                // A carving picked by position, so the level looks the same every time but not repetitive.
                const int variant = static_cast<int>((row * 3 + column * 5 + row * column) % brickVariants(*type));
                Brick brick = Brick::make(x + column * Brick::kWidth, y, *type, variant);
                if (*type == BrickType::Moving) {
                    brick.vx = cells[column] == '<' ? -Brick::kMovingSpeed : Brick::kMovingSpeed;
                }
                bricks.push_back(brick);
            }
        }
        y += Brick::kHeight;
    }
    return bricks;
}

}  // namespace btb
