#include "objects/Brick.h"

namespace btb {

int brickMaxHits(BrickType type) {
    switch (type) {
        case BrickType::Limestone:
            return 2;
        case BrickType::Granite:
        case BrickType::Healing:
            return 3;
        case BrickType::Moving:
            return 2;
        default:
            return 1;
    }
}

int brickVariants(BrickType type) {
    switch (type) {
        case BrickType::Jade:
        case BrickType::Gold:
        case BrickType::Moving:
            return 2;
        case BrickType::Obsidian:
        case BrickType::Explosive:
        case BrickType::Key:
        case BrickType::OpenObsidian:
            return 1;
        default:
            return kMaxBrickVariants;
    }
}

Brick Brick::make(float x, float y, BrickType type, int variant) {
    return {x, y, type, variant, brickMaxHits(type)};
}

bool Brick::hit(bool smash) {
    if (unbreakable()) {
        return false;
    }
    if (smash || hitsLeft <= 1) {
        return true;
    }
    --hitsLeft;
    healSeconds = 0.0f;
    return false;
}

}  // namespace btb
