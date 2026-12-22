#pragma once

#include "game/GameState.h"
#include "graphics/Art.h"
#include "view/Visuals.h"

namespace btb {

// Draws the field: the room, bricks, power-ups, paddle and balls, with the effects around them.
class View {
public:
    // Keeps a reference to `art`.
    explicit View(const Art& art) : art_(art) {}

    // Frames fall between game steps, so moving things are drawn part way from the last step to this one.
    // Otherwise a frame would show a whole step more or less than its neighbours, which looks like stutter.
    // `stepFraction` is how far the frame is between them, from 0 to 1.
    void draw(const GameState& state, const Visuals& visuals, float stepFraction) const;

private:
    void drawTorches(float clock) const;
    void drawBrick(const Brick& brick) const;
    void drawBall(const Ball& ball, bool onFire, float clock, float stepFraction) const;

    const Art& art_;
};

}  // namespace btb
