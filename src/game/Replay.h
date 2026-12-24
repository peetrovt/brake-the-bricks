#pragma once

#include <optional>
#include <string>
#include <vector>

namespace btb {

// What the player did that changes the game, apart from moving the paddle.
enum class Command {
    Proceed,  // Enter: start, carry on after a lost life or a finished level, try again after a game over
    Launch,   // Space before the ball is in play
    Fire,     // Space in play: launch held balls or shoot
    Restart,  // Restart level in the pause menu
    Debug,    // a debug key; the key is the command's argument
};
constexpr int kCommandCount = 5;

// A recorded game: where it started, the seed of the rules' random numbers, and what the player did at which game
// step. The game runs in fixed steps, so playing these back gives exactly the same game (on the same build).
struct Replay {
    struct Input {
        long step;  // in effect from this step on
        float direction;
        bool hasTarget;
        float targetX;
    };
    struct Event {
        long step;  // happens before this step
        Command command;
        int argument;
    };

    unsigned seed = 0;
    std::string startState;  // in the save file's format
    long steps = 0;          // how long it lasts
    std::vector<Input> inputs;
    std::vector<Event> events;

    std::string toText() const;
    // Empty if the text is not a replay.
    static std::optional<Replay> fromText(const std::string& text);
};

// Reading and writing replay files; empty paths and unreadable files give nothing.
std::optional<Replay> loadReplay(const std::string& path);
void saveReplay(const Replay& replay, const std::string& path);

}  // namespace btb
