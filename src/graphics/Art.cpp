#include "graphics/Art.h"

#include "objects/Player.h"

namespace btb {
namespace {

const char* brickTypeName(int type) {
    static const std::array<const char*, kBrickTypeCount> names = {
        "sandstone", "limestone", "granite", "jade", "gold", "obsidian", "explosive", "moving", "healing", "key",
        "obsidian",  // open obsidian looks like obsidian, with a crack overlay
    };
    return names[type];
}

// In PowerUpKind order; names the files in powerups/ and anim/.
const char* powerUpFile(int kind) {
    static const std::array<const char*, kPowerUpKindCount> names = {
        "life", "multiball", "expand", "shrink", "laser", "fireball", "slow", "bonus", "sticky",
    };
    return names[kind];
}

// Whether the art pack drew this type's cracks into its own sprites.
bool hasCrackSprites(BrickType type) {
    return type == BrickType::Limestone || type == BrickType::Granite;
}

}  // namespace

const Animation& Art::shatter(BrickType type) const {
    switch (type) {
        case BrickType::Explosive:
        case BrickType::Healing:
        case BrickType::OpenObsidian:
            return *shatterAnimations[static_cast<int>(BrickType::Granite)];
        case BrickType::Key:
            return *shatterAnimations[static_cast<int>(BrickType::Jade)];
        case BrickType::Moving:
            return *shatterAnimations[static_cast<int>(BrickType::Limestone)];
        default:
            return *shatterAnimations[static_cast<int>(type)];
    }
}

Art::Art(const std::string& dataDir) {
    const std::string art = dataDir + "/assets/";
    auto load = [&](const std::string& name) { return std::make_unique<gfx::Texture>(art + name); };
    auto strip = [&](const std::string& name, const AnimationInfo& info) {
        return std::make_unique<Animation>(art + "anim/" + name + ".png", info);
    };

    font = std::make_unique<gfx::Font>(dataDir + "/assets/fonts/LiberationSans-Bold.ttf");

    background = load("background/background.png");
    torchGlow = load("background/torch_glow.png");
    dustMoteImage = load("background/dust_mote.png");
    emberImage = load("background/ember.png");
    paddleImages[static_cast<int>(PaddleSize::Short)] = load("paddle/paddle_short.png");
    paddleImages[static_cast<int>(PaddleSize::Normal)] = load("paddle/paddle_normal.png");
    paddleImages[static_cast<int>(PaddleSize::Wide)] = load("paddle/paddle_long.png");
    ballImage = load("ball/ball.png");
    trailImage = load("ball/trail_particle.png");
    panelImage = load("ui/panel.png");
    bannerImage = load("ui/banner.png");
    lifeIcon = load("ui/life_icon.png");

    for (int type = 0; type < kBrickTypeCount; ++type) {
        const auto brickType = static_cast<BrickType>(type);
        for (int variant = 0; variant < brickVariants(brickType); ++variant) {
            const std::string base = std::string("bricks/") + brickTypeName(type) + "_" + static_cast<char>('a' + variant);
            brickImages[type][variant][0] = load(base + ".png");
            for (int cracks = 1; hasCrackSprites(brickType) && cracks < brickMaxHits(brickType); ++cracks) {
                brickImages[type][variant][cracks] = load(base + "_crack" + std::to_string(cracks) + ".png");
            }
        }
        if (type <= static_cast<int>(BrickType::Gold) && brickType != BrickType::Obsidian) {
            shatterAnimations[type] =
                strip(std::string("brick_shatter_") + brickTypeName(type), {320, 256, 18, 30.0f, false, 160.0f, 112.0f});
        }
    }
    for (int cracks = 1; cracks < kMaxBrickHits; ++cracks) {
        crackOverlays[cracks - 1] = load("cracks/crack_overlay_" + std::to_string(cracks) + ".png");
    }
    for (int kind = 0; kind < kPowerUpKindCount; ++kind) {
        const std::string name = std::string("powerup_") + powerUpFile(kind);
        powerUpImages[kind] = load("powerups/" + name + ".png");
        powerUpAnimations[kind] = strip(name, {64, 64, 12, 15.0f, true, 32.0f, 32.0f});
    }

    hitFlash = strip("brick_hit_flash", {128, 48, 6, 30.0f, false, 64.0f, 24.0f});
    obsidianClang = strip("brick_clang_obsidian", {128, 48, 8, 30.0f, false, 64.0f, 24.0f});
    impactDust = strip("impact_dust", {96, 96, 8, 24.0f, false, 48.0f, 67.0f});
    impactSpark = strip("impact_spark", {64, 64, 8, 30.0f, false, 32.0f, 32.0f});
    paddleGlow[static_cast<int>(PaddleSize::Short)] = strip("paddle_glow_short", {176, 48, 8, 24.0f, false, 88.0f, 24.0f});
    paddleGlow[static_cast<int>(PaddleSize::Normal)] = strip("paddle_glow_normal", {256, 48, 8, 24.0f, false, 128.0f, 24.0f});
    paddleGlow[static_cast<int>(PaddleSize::Wide)] = strip("paddle_glow_long", {352, 48, 8, 24.0f, false, 176.0f, 24.0f});
    torchFlame = strip("torch_flame", {64, 128, 8, 12.0f, true, 32.0f, 118.0f});
    ballFire = strip("ball_fire", {96, 96, 8, 15.0f, true, 48.0f, 61.0f});
    ballGlowPulse = strip("ball_glow_pulse", {96, 96, 8, 12.0f, true, 48.0f, 48.0f});
    ballLost = strip("ball_lost", {128, 128, 14, 30.0f, false, 64.0f, 40.0f});
    sparkleBurst = strip("sparkle_burst", {256, 256, 16, 24.0f, false, 128.0f, 128.0f});
    laserShot = strip("laser_shot", {16, 64, 4, 20.0f, true, 8.0f, 32.0f});
}

}  // namespace btb
