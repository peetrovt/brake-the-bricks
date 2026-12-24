#pragma once

#include "graphics/Animation.h"
#include "graphics/Renderer.h"
#include "objects/Brick.h"
#include "objects/PowerUp.h"

#include <array>
#include <memory>
#include <string>

namespace btb {

// Where the background image has its torches.
constexpr float kTorchY = 560.0f;
constexpr std::array<float, 2> kTorchX = {50.0f, 1870.0f};

// All the images, animations and the font. Create and destroy it while the OpenGL context is current.
struct Art {
    // Loads from `dataDir`, the folder holding assets/. Throws std::runtime_error if a file is missing.
    explicit Art(const std::string& dataDir);

    std::unique_ptr<gfx::Font> font;
    std::unique_ptr<gfx::Texture> background;
    std::unique_ptr<gfx::Texture> torchGlow;
    std::unique_ptr<gfx::Texture> dustMoteImage;
    std::unique_ptr<gfx::Texture> emberImage;
    std::array<std::unique_ptr<gfx::Texture>, 3> paddleImages;
    std::unique_ptr<gfx::Texture> ballImage;
    std::unique_ptr<gfx::Texture> trailImage;
    // By type, variant and number of cracks; combinations the art pack does not have stay empty, and are drawn as the
    // uncracked brick with crackOverlays on top.
    std::array<std::array<std::array<std::unique_ptr<gfx::Texture>, kMaxBrickHits>, kMaxBrickVariants>, kBrickTypeCount>
        brickImages;
    std::array<std::unique_ptr<gfx::Texture>, kMaxBrickHits - 1> crackOverlays;
    std::array<std::unique_ptr<gfx::Texture>, kPowerUpKindCount> powerUpImages;
    std::unique_ptr<gfx::Texture> panelImage;
    std::unique_ptr<gfx::Texture> bannerImage;
    std::unique_ptr<gfx::Texture> lifeIcon;

    // The newer brick types break like the stone they are closest to.
    const Animation& shatter(BrickType type) const;

    std::array<std::unique_ptr<Animation>, kBrickTypeCount> shatterAnimations;  // only for the art pack's stones
    std::unique_ptr<Animation> hitFlash;
    std::unique_ptr<Animation> obsidianClang;
    std::unique_ptr<Animation> impactDust;
    std::unique_ptr<Animation> impactSpark;
    std::array<std::unique_ptr<Animation>, 3> paddleGlow;
    std::unique_ptr<Animation> torchFlame;
    std::unique_ptr<Animation> ballFire;
    std::unique_ptr<Animation> ballGlowPulse;
    std::unique_ptr<Animation> ballLost;
    std::array<std::unique_ptr<Animation>, kPowerUpKindCount> powerUpAnimations;
    std::unique_ptr<Animation> sparkleBurst;
    std::unique_ptr<Animation> laserShot;
};

}  // namespace btb
