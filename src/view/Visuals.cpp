#include "view/Visuals.h"

#include "core/Random.h"

#include <algorithm>
#include <cmath>

namespace btb {
namespace {

constexpr float kFloatingTextSeconds = 1.2f;
constexpr float kShakeSeconds = 0.18f;
constexpr int kDustMoteCount = 60;
constexpr float kEmberInterval = 0.08f;
constexpr float kSparkleInterval = 0.15f;
constexpr float kSparkleSeconds = 3.0f;  // how long a cleared level keeps sparkling

}  // namespace

Visuals::Visuals(const Art& art) : art_(art) {
    for (int i = 0; i < kDustMoteCount; ++i) {
        // Part way through their lives, so the room is not empty at the start.
        dustMotes_.push_back(makeDustMote(effectRandomFloat(0.0f, 4.0f)));
    }
}

void Visuals::spawn(const Animation& animation, float x, float y, float rotation, gfx::Blend blend) {
    oneShots_.push_back({&animation, x, y, rotation, blend, 0.0f});
}

void Visuals::shakeScreen(float pixels) {
    // A weaker hit must not cut a stronger shake short.
    if (shakeSeconds_ <= 0.0f || pixels >= shakePixels_) {
        shakePixels_ = pixels;
        shakeSeconds_ = kShakeSeconds;
    }
}

Visuals::Particle Visuals::makeDustMote(float age) const {
    return {art_.dustMoteImage.get(),
            effectRandomFloat(kWallLeft, kWallRight),
            effectRandomFloat(kCeiling, kFieldHeight),
            effectRandomFloat(-14.0f, 14.0f),
            effectRandomFloat(-18.0f, 6.0f),
            effectRandomFloat(5.0f, 10.0f),
            0.4f,
            gfx::Blend::Normal,
            true,
            age};
}

void Visuals::update(float seconds, GameState& state) {
    clock_ += seconds;

    for (OneShot& shot : oneShots_) {
        shot.age += seconds;
    }
    oneShots_.erase(std::remove_if(oneShots_.begin(), oneShots_.end(),
                                   [](const OneShot& shot) { return shot.animation->finished(shot.age); }),
                    oneShots_.end());

    for (Brick& brick : state.bricks) {
        if (brick.hitSeconds >= 0.0f) {
            brick.hitSeconds += seconds;
            if ((brick.unbreakable() ? art_.obsidianClang : art_.hitFlash)->finished(brick.hitSeconds)) {
                brick.hitSeconds = -1.0f;
            }
        }
    }
    if (paddleGlowSeconds_ >= 0.0f) {
        paddleGlowSeconds_ += seconds;
        if (art_.paddleGlow[static_cast<int>(state.player.size())]->finished(paddleGlowSeconds_)) {
            paddleGlowSeconds_ = -1.0f;
        }
    }

    auto advance = [seconds](std::vector<Particle>& particles) {
        for (Particle& p : particles) {
            p.age += seconds;
            p.x += p.vx * seconds;
            p.y += p.vy * seconds;
        }
    };
    auto removeDead = [](std::vector<Particle>& particles) {
        particles.erase(std::remove_if(particles.begin(), particles.end(),
                                       [](const Particle& p) { return p.age >= p.life; }),
                        particles.end());
    };
    advance(dustMotes_);
    advance(embers_);
    advance(trail_);
    removeDead(embers_);
    removeDead(trail_);
    for (Particle& mote : dustMotes_) {
        if (mote.age >= mote.life) {
            mote = makeDustMote(0.0f);
        }
    }

    emberTimer_ -= seconds;
    if (emberTimer_ <= 0.0f) {
        emberTimer_ = kEmberInterval;
        const float x = kTorchX[effectRandomInt(static_cast<int>(kTorchX.size()))];
        embers_.push_back({art_.emberImage.get(), x + effectRandomFloat(-12.0f, 12.0f), kTorchY - effectRandomFloat(30.0f, 80.0f),
                           effectRandomFloat(-25.0f, 25.0f), effectRandomFloat(-150.0f, -60.0f), effectRandomFloat(0.7f, 1.5f), 1.0f,
                           gfx::Blend::Additive, false, 0.0f});
    }

    bannerSeconds_ += seconds;
    sparkleTimer_ -= seconds;
    if ((state.phase == Phase::LevelComplete || state.phase == Phase::Won) && bannerSeconds_ < kSparkleSeconds &&
        sparkleTimer_ <= 0.0f) {
        sparkleTimer_ = kSparkleInterval;
        spawn(*art_.sparkleBurst, effectRandomFloat(kWallLeft + 128.0f, kWallRight - 128.0f),
              effectRandomFloat(kCeiling + 128.0f, 900.0f), 0.0f, gfx::Blend::Additive);
    }

    shakeSeconds_ = std::max(0.0f, shakeSeconds_ - seconds);
    const float shake = shakePixels_ * shakeSeconds_ / kShakeSeconds;
    shakeX_ = shakeSeconds_ > 0.0f ? effectRandomFloat(-shake, shake) : 0.0f;
    shakeY_ = shakeSeconds_ > 0.0f ? effectRandomFloat(-shake, shake) : 0.0f;
}

void Visuals::addTrail(float x, float y) {
    trail_.push_back({art_.trailImage.get(), x, y, 0.0f, 0.0f, 0.22f, 0.7f, gfx::Blend::Additive, false, 0.0f});
}

void Visuals::showPowerUpText(const std::string& text, float x) {
    // Labels of power-ups caught close together stack upwards instead of overlapping.
    const auto recent = std::count_if(floatingTexts_.begin(), floatingTexts_.end(),
                                      [](const FloatingText& label) { return !label.combo && label.age < 0.4f; });
    floatingTexts_.push_back({text, x, Player::kTop - 60.0f - 40.0f * recent, 0.0f, false});
}

void Visuals::showComboText(int multiplier, float x, float y) {
    // Only the latest multiplier is shown: fast combos would pile their labels on top of each other.
    floatingTexts_.erase(std::remove_if(floatingTexts_.begin(), floatingTexts_.end(),
                                        [](const FloatingText& text) { return text.combo; }),
                         floatingTexts_.end());
    floatingTexts_.push_back({"COMBO \xD7" + std::to_string(multiplier), x, y, 0.0f, true});
}

void Visuals::clearLevel() {
    oneShots_.clear();
    trail_.clear();
    paddleGlowSeconds_ = -1.0f;
}

void Visuals::updateTexts(float seconds) {
    for (auto it = floatingTexts_.begin(); it != floatingTexts_.end();) {
        it->age += seconds;
        it->y -= 60.0f * seconds;
        it = it->age > kFloatingTextSeconds ? floatingTexts_.erase(it) : it + 1;
    }
}

void Visuals::drawRoomParticles() const {
    draw(dustMotes_);
    draw(embers_);
}

void Visuals::drawOneShots() const {
    for (const OneShot& shot : oneShots_) {
        shot.animation->draw(shot.age, shot.x, shot.y, shot.rotation, shot.blend);
    }
}

void Visuals::drawTexts() const {
    for (const FloatingText& text : floatingTexts_) {
        const float size = 44.0f;
        art_.font->draw(text.text, text.x - art_.font->width(text.text, size) * 0.5f, text.y, size,
                        {1.0f, 0.95f, 0.6f, 1.0f - text.age / kFloatingTextSeconds});
    }
}

void Visuals::draw(const std::vector<Particle>& particles) const {
    for (const Particle& p : particles) {
        const float t = p.age / p.life;
        const float alpha = p.brightness * (p.fadeIn ? std::sin(std::clamp(t, 0.0f, 1.0f) * kPi) : 1.0f - t);
        const float half = p.image->width() * 0.5f * (1.0f - 0.4f * t);
        gfx::drawImage(*p.image, {p.x - half, p.y - half, 2.0f * half, 2.0f * half}, alpha, p.blend);
    }
}

}  // namespace btb
