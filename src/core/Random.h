#pragma once

#include <random>

namespace btb {

// Two generators. The rules draw from the first, which can be seeded and saved, so that a recorded seed and the
// same inputs play a game out again exactly. Particles, screen shake and sound variants draw from the second,
// which runs at the frame rate and so would put a replay out of step.

// Uniform integer in [0, bound), for the rules.
int randomInt(int bound);
// Uniform real in [min, max), for the rules.
float randomFloat(float min, float max);
void seedRandom(unsigned seed);
// A fresh seed from the operating system.
unsigned newRandomSeed();
// The rules' generator as it is now, to put back after a replay has used it.
std::mt19937 randomState();
void restoreRandom(const std::mt19937& state);

// For what only shows or sounds: uniform integer in [0, bound) and real in [min, max).
int effectRandomInt(int bound);
float effectRandomFloat(float min, float max);

}  // namespace btb
