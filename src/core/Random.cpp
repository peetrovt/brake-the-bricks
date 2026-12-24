#include "core/Random.h"

namespace btb {
namespace {

std::mt19937& rules() {
    static std::mt19937 engine{std::random_device{}()};
    return engine;
}

std::mt19937& effects() {
    static std::mt19937 engine{std::random_device{}()};
    return engine;
}

}  // namespace

int randomInt(int bound) {
    return std::uniform_int_distribution<int>(0, bound - 1)(rules());
}

float randomFloat(float min, float max) {
    return std::uniform_real_distribution<float>(min, max)(rules());
}

void seedRandom(unsigned seed) {
    rules().seed(seed);
}

unsigned newRandomSeed() {
    return std::random_device{}();
}

std::mt19937 randomState() {
    return rules();
}

void restoreRandom(const std::mt19937& state) {
    rules() = state;
}

int effectRandomInt(int bound) {
    return std::uniform_int_distribution<int>(0, bound - 1)(effects());
}

float effectRandomFloat(float min, float max) {
    return std::uniform_real_distribution<float>(min, max)(effects());
}

}  // namespace btb
