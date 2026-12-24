#include "view/View.h"

#include <array>
#include <cmath>

namespace btb {
namespace {

// brick_hit_flash in atlas.json: how far the brick is nudged on each frame.
constexpr std::array<std::array<float, 2>, 6> kHitShake = {
    {{0.0f, 0.0f}, {3.0f, -1.0f}, {-3.0f, 1.0f}, {2.0f, 0.0f}, {-1.0f, 0.0f}, {0.0f, 0.0f}}};

}  // namespace

void View::drawTorches(float clock) const {
    for (size_t i = 0; i < kTorchX.size(); ++i) {
        // Between 0.8 and 1.0; the two torches flicker out of step.
        const float flicker = 0.9f + 0.06f * std::sin(clock * 11.0f + i * 2.0f) + 0.04f * std::sin(clock * 23.0f + i);
        const float half = art_.torchGlow->width() * 0.5f;
        gfx::drawImage(*art_.torchGlow, {kTorchX[i] - half, kTorchY - half, 2.0f * half, 2.0f * half}, flicker,
                       gfx::Blend::Additive);
        art_.torchFlame->draw(clock + i * 0.31f, kTorchX[i], kTorchY);
    }
}

void View::drawBrick(const Brick& brick) const {
    const bool animating = brick.hitSeconds >= 0.0f;
    if (animating && brick.unbreakable()) {
        art_.obsidianClang->draw(brick.hitSeconds, brick.centerX(), brick.centerY());
        return;
    }
    float dx = 0.0f;
    float dy = 0.0f;
    if (animating) {
        const auto& nudge = kHitShake[art_.hitFlash->frameAt(brick.hitSeconds)];
        dx = nudge[0];
        dy = nudge[1];
    }
    const auto& images = art_.brickImages[static_cast<int>(brick.type)][brick.variant];
    const int cracks = brick.cracks();
    const gfx::Rect rect{brick.x + dx, brick.y + dy, Brick::kWidth, Brick::kHeight};
    if (images[cracks]) {
        gfx::drawImage(*images[cracks], rect);
    } else {
        gfx::drawImage(*images[0], rect);
        gfx::drawImage(*art_.crackOverlays[cracks - 1], rect);
    }
    if (brick.type == BrickType::OpenObsidian) {
        gfx::drawImage(*art_.crackOverlays.back(), rect);
    }
    if (animating) {
        art_.hitFlash->draw(brick.hitSeconds, brick.centerX() + dx, brick.centerY() + dy, 0.0f, gfx::Blend::Additive);
    }
}

void View::drawBall(const Ball& ball, bool onFire, float clock, float stepFraction) const {
    const float x = ball.previousX + (ball.x - ball.previousX) * stepFraction;
    const float y = ball.previousY + (ball.y - ball.previousY) * stepFraction;
    art_.ballGlowPulse->draw(clock, x, y, 0.0f, gfx::Blend::Additive);
    if (onFire) {
        // The flame points up in the sprite; this turns it to trail behind the ball.
        art_.ballFire->draw(clock, x, y, std::atan2(ball.dy, ball.dx) - kPi * 0.5f);
    } else {
        gfx::drawImage(*art_.ballImage, {x - Ball::kRadius, y - Ball::kRadius, 2.0f * Ball::kRadius, 2.0f * Ball::kRadius});
    }
}

void View::draw(const GameState& state, const Visuals& visuals, float stepFraction) const {
    // Under the shaken copy, so the edges it uncovers show the wall rather than black.
    gfx::drawImage(*art_.background, {0.0f, 0.0f, kFieldWidth, kFieldHeight});
    gfx::setOffset(visuals.shakeX(), visuals.shakeY());
    gfx::drawImage(*art_.background, {0.0f, 0.0f, kFieldWidth, kFieldHeight});

    drawTorches(visuals.clock());
    visuals.drawRoomParticles();

    for (const Brick& brick : state.bricks) {
        drawBrick(brick);
    }

    // How long ago lasers and power-ups, which move in straight lines, were where they are drawn.
    const float behind = state.phase == Phase::Playing ? (1.0f - stepFraction) * static_cast<float>(kStepSeconds) : 0.0f;

    for (const Laser& laser : state.lasers) {
        art_.laserShot->draw(visuals.clock(), laser.x, laser.y + Laser::kSpeed * behind + Laser::kHeight * 0.5f, 0.0f,
                             gfx::Blend::Additive);
    }
    for (const PowerUp& powerUp : state.powerUps) {
        art_.powerUpAnimations[static_cast<int>(powerUp.kind)]->draw(visuals.clock(), powerUp.x,
                                                                     powerUp.y - powerUp.speed * behind);
    }

    const int paddleSize = static_cast<int>(state.player.size());
    Rect paddle = state.player.rect();
    const float paddleX = state.previousPaddleX + (state.player.centerX() - state.previousPaddleX) * stepFraction;
    paddle.x = paddleX - paddle.w * 0.5f;
    if (visuals.paddleGlowSeconds() >= 0.0f) {
        art_.paddleGlow[paddleSize]->draw(visuals.paddleGlowSeconds(), paddleX, paddle.y + paddle.h * 0.5f);
    } else {
        gfx::drawImage(*art_.paddleImages[paddleSize], {paddle.x, paddle.y, paddle.w, paddle.h});
    }

    visuals.drawTrail();
    for (const Ball& ball : state.balls) {
        drawBall(ball, state.active(Effect::Fireball), visuals.clock(), stepFraction);
    }
    visuals.drawOneShots();

    gfx::setOffset(0.0f, 0.0f);

    visuals.drawTexts();
}

}  // namespace btb
