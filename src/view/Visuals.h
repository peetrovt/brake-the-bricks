#pragma once

#include "game/GameState.h"
#include "graphics/Animation.h"
#include "graphics/Art.h"
#include "graphics/Renderer.h"

#include <string>
#include <vector>

namespace btb {

// What moves on screen without affecting the rules: particles, one-off animations, floating labels and screen shake.
class Visuals {
public:
    // Keeps a reference to `art`.
    explicit Visuals(const Art& art);

    // Plays a non-looping animation once at (x, y).
    void spawn(const Animation& animation, float x, float y, float rotation = 0.0f,
               gfx::Blend blend = gfx::Blend::Normal);
    void shakeScreen(float pixels);
    void addTrail(float x, float y);
    void glowPaddle() { paddleGlowSeconds_ = 0.0f; }
    void restartBanner() { bannerSeconds_ = 0.0f; }
    void showPowerUpText(const std::string& text, float x);
    // Replaces the label of an earlier combo.
    void showComboText(int multiplier, float x, float y);

    // Removes what belongs to the level being left; the room's dust and embers stay.
    void clearLevel();
    void clearTexts() { floatingTexts_.clear(); }

    // Runs in real time, also while the game is paused. Also ages the hit animations kept in the bricks.
    void update(float seconds, GameState& state);
    // Separate from update() because the labels stand still while the game is paused.
    void updateTexts(float seconds);

    void drawRoomParticles() const;
    void drawTrail() const { draw(trail_); }
    void drawOneShots() const;
    void drawTexts() const;

    float clock() const { return clock_; }  // drives the looping animations
    float bannerSeconds() const { return bannerSeconds_; }
    float paddleGlowSeconds() const { return paddleGlowSeconds_; }
    float shakeX() const { return shakeX_; }
    float shakeY() const { return shakeY_; }

private:
    // A short label that rises and fades where a power-up was caught or a combo grew.
    struct FloatingText {
        std::string text;
        float x;
        float y;
        float age;  // seconds
        bool combo;
    };

    // A non-looping animation playing somewhere on the field.
    struct OneShot {
        const Animation* animation;
        float x;
        float y;
        float rotation;
        gfx::Blend blend;
        float age;  // seconds
    };

    struct Particle {
        const gfx::Texture* image;
        float x;  // centre
        float y;
        float vx;
        float vy;
        float life;  // seconds
        float brightness;
        gfx::Blend blend;
        bool fadeIn;  // otherwise it starts at full brightness
        float age;   // seconds
    };

    Particle makeDustMote(float age) const;
    void draw(const std::vector<Particle>& particles) const;

    const Art& art_;
    std::vector<FloatingText> floatingTexts_;
    std::vector<OneShot> oneShots_;
    std::vector<Particle> dustMotes_;
    std::vector<Particle> embers_;
    std::vector<Particle> trail_;
    float clock_ = 0.0f;
    float emberTimer_ = 0.0f;
    float sparkleTimer_ = 0.0f;
    float bannerSeconds_ = 0.0f;       // since the current message appeared
    float paddleGlowSeconds_ = -1.0f;  // since the last bounce; negative when not animating
    float shakeSeconds_ = 0.0f;        // time left
    float shakePixels_ = 0.0f;
    float shakeX_ = 0.0f;
    float shakeY_ = 0.0f;
};

}  // namespace btb
