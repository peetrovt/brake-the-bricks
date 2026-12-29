#pragma once

#include "game/PaddleInput.h"

#include <functional>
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

// Records a game as it is played.
class ReplayRecorder {
public:
    bool recording() const { return replay_.has_value(); }
    // Starts recording, unless it already is: from `startState` (in the save file's format), with a fresh seed for
    // the rules' random numbers, which it sets.
    void begin(const std::string& startState);
    // Drops the recording; the next begin() starts a new one.
    void stop() { replay_.reset(); }
    // Before the next step. Only changes of the input are kept.
    void command(Command what, int argument);
    void input(const PaddleInput& input);
    // The game ended during the step being played: the recording finishes once it has counted.
    void endAfterStep() { ending_ = true; }
    // Counts a step while recording. Returns the finished replay, and stops, if the game ended during it.
    std::optional<Replay> stepDone();
    // The recording as far as it has got.
    Replay soFar() const;

private:
    std::optional<Replay> replay_;
    long steps_ = 0;
    bool ending_ = false;
};

// Plays a replay back, step by step.
class ReplayPlayer {
public:
    explicit ReplayPlayer(Replay replay) : replay_(std::move(replay)) {}

    bool finished() const { return step_ >= replay_.steps; }
    // Carries out the commands due before the next step with `perform`, and returns the paddle input for that step.
    const PaddleInput& next(const std::function<void(Command, int)>& perform);
    void stepDone() { ++step_; }

private:
    Replay replay_;
    long step_ = 0;
    size_t nextInput_ = 0;
    size_t nextEvent_ = 0;
    PaddleInput input_;
};

// Reading and writing replay files; empty paths and unreadable files give nothing.
std::optional<Replay> loadReplay(const std::string& path);
void saveReplay(const Replay& replay, const std::string& path);

}  // namespace btb
