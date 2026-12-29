#include "game/Replay.h"

#include "core/Random.h"

#include <filesystem>
#include <fstream>
#include <limits>
#include <sstream>
#include <system_error>

namespace btb {
namespace {

constexpr const char* kHeader = "brake-the-bricks-replay";
constexpr int kVersion = 1;
constexpr size_t kMaxEntries = 100000000;

}  // namespace

std::string Replay::toText() const {
    std::ostringstream out;
    out.precision(std::numeric_limits<float>::max_digits10);
    out << kHeader << ' ' << kVersion << '\n';
    out << "seed " << seed << '\n';
    out << "steps " << steps << '\n';
    out << "state " << startState.size() << '\n' << startState;
    out << "inputs " << inputs.size() << '\n';
    for (const Input& input : inputs) {
        out << input.step << ' ' << input.direction << ' ' << input.hasTarget << ' ' << input.targetX << '\n';
    }
    out << "events " << events.size() << '\n';
    for (const Event& event : events) {
        out << event.step << ' ' << static_cast<int>(event.command) << ' ' << event.argument << '\n';
    }
    return out.str();
}

std::optional<Replay> Replay::fromText(const std::string& text) {
    std::istringstream in(text);
    auto expect = [&in](const char* name) {
        std::string word;
        if (in >> word && word != name) {
            in.setstate(std::ios::failbit);
        }
        return static_cast<bool>(in);
    };
    Replay replay;
    int version = 0;
    if (!(expect(kHeader) && in >> version) || version != kVersion) {
        return std::nullopt;
    }
    size_t stateLength = 0;
    expect("seed") && in >> replay.seed;
    expect("steps") && in >> replay.steps;
    if (!(expect("state") && in >> stateLength) || stateLength > text.size()) {
        return std::nullopt;
    }
    in.get();  // the line break after the length
    replay.startState.resize(stateLength);
    in.read(replay.startState.data(), static_cast<std::streamsize>(stateLength));

    size_t count = 0;
    if (!(expect("inputs") && in >> count) || count > kMaxEntries) {
        return std::nullopt;
    }
    replay.inputs.resize(count);
    long last = -1;
    for (Input& input : replay.inputs) {
        in >> input.step >> input.direction >> input.hasTarget >> input.targetX;
        if (!in || input.step < last) {
            return std::nullopt;
        }
        last = input.step;
    }
    if (!(expect("events") && in >> count) || count > kMaxEntries) {
        return std::nullopt;
    }
    replay.events.resize(count);
    last = -1;
    for (Event& event : replay.events) {
        int command = 0;
        in >> event.step >> command >> event.argument;
        if (!in || event.step < last || command < 0 || command >= kCommandCount) {
            return std::nullopt;
        }
        event.command = static_cast<Command>(command);
        last = event.step;
    }
    if (!in || replay.steps < 0) {
        return std::nullopt;
    }
    return replay;
}

void ReplayRecorder::begin(const std::string& startState) {
    if (replay_) {
        return;
    }
    replay_.emplace();
    replay_->seed = newRandomSeed();
    seedRandom(replay_->seed);
    replay_->startState = startState;
    steps_ = 0;
}

void ReplayRecorder::command(Command what, int argument) {
    replay_->events.push_back({steps_, what, argument});
}

void ReplayRecorder::input(const PaddleInput& input) {
    const Replay::Input entry{steps_, input.direction, input.targetX.has_value(), input.targetX.value_or(0.0f)};
    auto& inputs = replay_->inputs;
    if (!inputs.empty()) {
        const Replay::Input& last = inputs.back();
        if (last.direction == entry.direction && last.hasTarget == entry.hasTarget &&
            (!entry.hasTarget || last.targetX == entry.targetX)) {
            return;
        }
    }
    inputs.push_back(entry);
}

std::optional<Replay> ReplayRecorder::stepDone() {
    ++steps_;
    if (!ending_) {
        return std::nullopt;
    }
    ending_ = false;
    std::optional<Replay> finished = std::move(replay_);
    replay_.reset();
    finished->steps = steps_;
    return finished;
}

Replay ReplayRecorder::soFar() const {
    Replay replay = *replay_;
    replay.steps = steps_;
    return replay;
}

const PaddleInput& ReplayPlayer::next(const std::function<void(Command, int)>& perform) {
    while (nextEvent_ < replay_.events.size() && replay_.events[nextEvent_].step == step_) {
        const Replay::Event& event = replay_.events[nextEvent_++];
        perform(event.command, event.argument);
    }
    while (nextInput_ < replay_.inputs.size() && replay_.inputs[nextInput_].step == step_) {
        const Replay::Input& input = replay_.inputs[nextInput_++];
        input_.direction = input.direction;
        input_.targetX = input.hasTarget ? std::optional<float>(input.targetX) : std::nullopt;
    }
    return input_;
}

std::optional<Replay> loadReplay(const std::string& path) {
    if (path.empty()) {
        return std::nullopt;
    }
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        return std::nullopt;
    }
    std::ostringstream text;
    text << in.rdbuf();
    return Replay::fromText(text.str());
}

void saveReplay(const Replay& replay, const std::string& path) {
    if (path.empty()) {
        return;
    }
    const std::filesystem::path file(path);
    std::error_code error;
    std::filesystem::create_directories(file.parent_path(), error);
    // Written next to the file and renamed over it, like the save.
    const std::filesystem::path temporary = file.string() + ".tmp";
    {
        std::ofstream out(temporary, std::ios::binary);
        out << replay.toText();
        if (!out.flush()) {
            out.close();
            std::filesystem::remove(temporary, error);
            return;
        }
    }
    std::filesystem::rename(temporary, file, error);
}

}  // namespace btb
