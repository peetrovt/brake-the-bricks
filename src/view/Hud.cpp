#include "view/Hud.h"

#include "game/Level.h"

#include <algorithm>
#include <array>

namespace btb {
namespace {

constexpr float kBannerCentreY = 800.0f;
constexpr float kPanelY = 12.0f;
constexpr float kPanelWidth = 400.0f;
constexpr float kPanelHeight = 80.0f;
constexpr float kBannerGrowSeconds = 0.35f;

// In Effect order: the power-up whose icon shows it in the HUD.
constexpr std::array<PowerUpKind, kEffectCount> kEffectIcons = {PowerUpKind::Fireball, PowerUpKind::Laser,
                                                                PowerUpKind::Slow, PowerUpKind::Sticky};

// Menus grow with their items, centred on the field.
constexpr float kMenuWidth = 720.0f;
constexpr float kMenuItemsTop = 190.0f;  // from the top of the panel
constexpr float kMenuItemStep = 84.0f;
constexpr float kMenuItemHeight = 68.0f;
constexpr float kMenuBottom = 80.0f;  // below the last item, for the hint

gfx::Rect menuPanel(int count) {
    const float height = kMenuItemsTop + count * kMenuItemStep + kMenuBottom;
    return {(kFieldWidth - kMenuWidth) * 0.5f, (kFieldHeight - height) * 0.5f, kMenuWidth, height};
}

gfx::Rect menuButton(int count, int item) {
    const gfx::Rect panel = menuPanel(count);
    return {panel.x + 80.0f, panel.y + kMenuItemsTop + item * kMenuItemStep, panel.w - 160.0f, kMenuItemHeight};
}

const gfx::Color kMessageColor{1.0f, 0.82f, 0.42f, 1.0f};
const gfx::Color kHudColor{0.99f, 0.87f, 0.58f, 1.0f};
const gfx::Color kWhite{1.0f, 1.0f, 1.0f, 1.0f};

}  // namespace

void Hud::draw(const GameState& state, const Screen& screen, float bannerSeconds, const MenuView* menu,
               const ScoreBoard& scores) const {
    if (state.phase == Phase::Ready || state.phase == Phase::LevelComplete || state.phase == Phase::GameOver ||
        state.phase == Phase::Won) {
        drawBanner(screen.message, bannerSeconds);
        if (state.phase == Phase::Won) {
            // Under the banner, above the paddle.
            const std::string text = "Enter - On to endless mode";
            const float size = 40.0f;
            gfx::Color color = kMessageColor;
            color.a = std::min(bannerSeconds / kBannerGrowSeconds, 1.0f);
            art_.font->draw(text, (kFieldWidth - art_.font->width(text, size)) * 0.5f, 925.0f, size, color);
        } else if (state.phase == Phase::GameOver && screen.newBest) {
            // Under the banner, above the paddle.
            const std::string text = "New best score!";
            const float size = 40.0f;
            gfx::Color color = kMessageColor;
            color.a = std::min(bannerSeconds / kBannerGrowSeconds, 1.0f);
            art_.font->draw(text, (kFieldWidth - art_.font->width(text, size)) * 0.5f, 925.0f, size, color);
        }
    } else if (state.phase != Phase::Playing && !screen.message.empty()) {
        drawMessage(screen.message);
    }
    drawPanels(state, screen);
    if (!screen.replayLabel.empty()) {
        // In the gap between the frieze and the top row of bricks.
        const std::string text = screen.replayLabel + " - press any key";
        const float size = 34.0f;
        art_.font->draw(text, (kFieldWidth - art_.font->width(text, size)) * 0.5f, 128.0f, size, kMessageColor);
    }
    if (screen.helpVisible) {
        drawHelp();
    }
    if (menu) {
        drawMenu(*menu);
    }
    if (scores.entering()) {
        drawInitials(state, scores);
    } else if (scores.showing()) {
        drawHighScores(screen, scores);
    }
}

int Hud::menuChoiceAt(int count, float x, float y) {
    for (int i = 0; i < count; ++i) {
        const gfx::Rect button = menuButton(count, i);
        if (x >= button.x && x < button.x + button.w && y >= button.y && y < button.y + button.h) {
            return i;
        }
    }
    return -1;
}

gfx::Rect Hud::menuSlider(int count, int item) {
    const gfx::Rect button = menuButton(count, item);
    return {button.x + button.w * 0.45f, button.y + 22.0f, button.w * 0.5f, button.h - 44.0f};
}

void Hud::drawMenu(const MenuView& menu) const {
    const int count = static_cast<int>(menu.items.size());
    const gfx::Rect panel = menuPanel(count);
    gfx::fillRect({0.0f, 0.0f, kFieldWidth, kFieldHeight}, {0.0f, 0.0f, 0.0f, 0.55f});
    gfx::fillRect(panel, {0.13f, 0.09f, 0.05f, 0.96f});

    auto centred = [&](const std::string& text, float y, float size, const gfx::Color& color) {
        art_.font->draw(text, panel.x + (panel.w - art_.font->width(text, size)) * 0.5f, y, size, color);
    };
    centred(menu.title, panel.y + 40.0f, 60.0f, kMessageColor);
    centred(menu.note, panel.y + 120.0f, 30.0f, {1.0f, 1.0f, 1.0f, 0.6f});

    const float size = 42.0f;
    for (int i = 0; i < count; ++i) {
        const MenuItem& item = menu.items[i];
        const gfx::Rect button = menuButton(count, i);
        const bool selected = i == menu.choice;
        gfx::fillRect(button, selected ? gfx::Color{0.45f, 0.32f, 0.15f, 1.0f} : gfx::Color{1.0f, 1.0f, 1.0f, 0.08f});
        const gfx::Color color = selected ? kMessageColor : kWhite;
        const float textY = button.y + (button.h - size * 1.15f) * 0.5f;
        if (item.value.empty() && item.level < 0) {
            art_.font->draw(item.label, button.x + (button.w - art_.font->width(item.label, size)) * 0.5f, textY, size, color);
            continue;
        }
        art_.font->draw(item.label, button.x + 30.0f, textY, size, color);
        if (item.level >= 0) {
            // One block per step of the volume.
            const gfx::Rect bar = menuSlider(count, i);
            const float gap = 4.0f;
            const float block = (bar.w - gap * (Settings::kMaxVolume - 1)) / Settings::kMaxVolume;
            for (int step = 0; step < Settings::kMaxVolume; ++step) {
                const bool lit = step < item.level;
                gfx::fillRect({bar.x + step * (block + gap), bar.y, block, bar.h},
                              lit ? color : gfx::Color{1.0f, 1.0f, 1.0f, 0.15f});
            }
        } else {
            art_.font->draw(item.value, button.x + button.w - 30.0f - art_.font->width(item.value, size), textY, size, color);
        }
    }
    centred(menu.hint, panel.y + panel.h - 55.0f, 22.0f, {1.0f, 1.0f, 1.0f, 0.6f});
}

void Hud::drawInitials(const GameState& state, const ScoreBoard& scores) const {
    const gfx::Rect panel{560.0f, 280.0f, 800.0f, 500.0f};
    gfx::fillRect({0.0f, 0.0f, kFieldWidth, kFieldHeight}, {0.0f, 0.0f, 0.0f, 0.55f});
    gfx::fillRect(panel, {0.13f, 0.09f, 0.05f, 0.96f});
    auto centred = [&](const std::string& text, float y, float size, const gfx::Color& color) {
        art_.font->draw(text, panel.x + (panel.w - art_.font->width(text, size)) * 0.5f, y, size, color);
    };
    centred("New high score!", panel.y + 40.0f, 60.0f, kMessageColor);
    centred("Score " + std::to_string(state.score) + " - enter your initials", panel.y + 125.0f, 32.0f, kWhite);

    const float box = 110.0f;
    const float gap = 30.0f;
    const float left = panel.x + (panel.w - (kInitialsLength * box + (kInitialsLength - 1) * gap)) * 0.5f;
    for (int i = 0; i < kInitialsLength; ++i) {
        const gfx::Rect cell{left + i * (box + gap), panel.y + 190.0f, box, box * 1.2f};
        const bool selected = i == scores.cursor();
        gfx::fillRect(cell, selected ? gfx::Color{0.45f, 0.32f, 0.15f, 1.0f} : gfx::Color{1.0f, 1.0f, 1.0f, 0.08f});
        const std::string letter(1, scores.initials()[i]);
        const float size = 100.0f;
        art_.font->draw(letter, cell.x + (cell.w - art_.font->width(letter, size)) * 0.5f,
                        cell.y + (cell.h - size * 1.15f) * 0.5f, size, selected ? kMessageColor : kWhite);
    }
    centred("Type, or Up / Down - Letter    Left / Right - Move    Enter - Done", panel.y + 420.0f, 24.0f,
            {1.0f, 1.0f, 1.0f, 0.6f});
}

void Hud::drawHighScores(const Screen& screen, const ScoreBoard& scores) const {
    const gfx::Rect panel{460.0f, 150.0f, 1000.0f, 780.0f};
    gfx::fillRect({0.0f, 0.0f, kFieldWidth, kFieldHeight}, {0.0f, 0.0f, 0.0f, 0.55f});
    gfx::fillRect(panel, {0.13f, 0.09f, 0.05f, 0.96f});
    auto centred = [&](const std::string& text, float y, float size, const gfx::Color& color) {
        art_.font->draw(text, panel.x + (panel.w - art_.font->width(text, size)) * 0.5f, y, size, color);
    };
    centred("High scores", panel.y + 35.0f, 60.0f, kMessageColor);

    const float size = 36.0f;
    const float rowHeight = 54.0f;
    const float top = panel.y + 140.0f;
    // Column positions; the rank and score are right-aligned.
    const float rankRight = panel.x + 110.0f;
    const float initialsX = panel.x + 150.0f;
    const float scoreRight = panel.x + 470.0f;
    const float levelX = panel.x + 530.0f;
    const float dateX = panel.x + 720.0f;
    const gfx::Color dim{1.0f, 1.0f, 1.0f, 0.6f};
    art_.font->draw("Score", scoreRight - art_.font->width("Score", 26.0f), top - 45.0f, 26.0f, dim);
    art_.font->draw("Level", levelX, top - 45.0f, 26.0f, dim);
    art_.font->draw("Date", dateX, top - 45.0f, 26.0f, dim);
    if (scores.table().empty()) {
        centred("No scores yet.", top + 200.0f, size, dim);
    }
    for (size_t i = 0; i < scores.table().size(); ++i) {
        const HighScore& entry = scores.table()[i];
        const float y = top + i * rowHeight;
        const bool highlight = static_cast<int>(i) == scores.highlight();
        if (highlight) {
            gfx::fillRect({panel.x + 40.0f, y - 6.0f, panel.w - 80.0f, rowHeight - 4.0f}, {0.45f, 0.32f, 0.15f, 1.0f});
        }
        const gfx::Color color = highlight ? kMessageColor : kWhite;
        const std::string rank = std::to_string(i + 1) + ".";
        const std::string score = std::to_string(entry.score);
        art_.font->draw(rank, rankRight - art_.font->width(rank, size), y, size, color);
        art_.font->draw(entry.initials, initialsX, y, size, color);
        art_.font->draw(score, scoreRight - art_.font->width(score, size), y, size, color);
        const std::string level = entry.level <= 0               ? "-"
                                  : entry.level > screen.levelCount ? "E" + std::to_string(entry.level - screen.levelCount)
                                                                    : std::to_string(entry.level);
        art_.font->draw(level, levelX, y, size, color);
        art_.font->draw(entry.date.empty() ? "-" : entry.date, dateX, y, size, color);
    }
    centred("Enter - Close", panel.y + panel.h - 55.0f, 24.0f, dim);
}

void Hud::drawMessage(const std::string& text) const {
    // As big as fits the field, up to the size the font is sharp at.
    const float size = std::min(1600.0f / art_.font->width(text, 1.0f), 90.0f);
    const float x = (kFieldWidth - art_.font->width(text, size)) * 0.5f;
    // Between the lowest brick row of the tallest level and the paddle.
    const float y = 840.0f - 0.5f * size;
    art_.font->draw(text, x, y, size, kMessageColor);
}

void Hud::drawBanner(const std::string& text, float bannerSeconds) const {
    const float t = std::min(bannerSeconds / kBannerGrowSeconds, 1.0f);
    const float scale = 0.3f + 0.7f * (1.0f - (1.0f - t) * (1.0f - t) * (1.0f - t));
    const float width = art_.bannerImage->width() * scale;
    const float height = art_.bannerImage->height() * scale;
    gfx::drawImage(*art_.bannerImage, {(kFieldWidth - width) * 0.5f, kBannerCentreY - height * 0.5f, width, height}, t);

    const float size = std::min(780.0f / art_.font->width(text, 1.0f), 90.0f) * scale;
    gfx::Color color = kMessageColor;
    color.a = t;
    // The capitals of this font sit just below the middle of the line.
    art_.font->draw(text, (kFieldWidth - art_.font->width(text, size)) * 0.5f, kBannerCentreY - 0.57f * size, size, color);
}

void Hud::drawPanels(const GameState& state, const Screen& screen) const {
    const float size = 40.0f;
    const float spacing = 60.0f;
    const float textY = kPanelY + (kPanelHeight - size * 1.15f) * 0.5f;
    const float panelStep = kPanelWidth + 10.0f;

    auto panel = [&](int index) {
        const float x = 20.0f + index * panelStep;
        gfx::drawImage(*art_.panelImage, {x, kPanelY, kPanelWidth, kPanelHeight});
        return x;
    };
    auto centred = [&](float panelX, float width) { return panelX + (kPanelWidth - width) * 0.5f; };

    // The score with the best score in smaller type below it.
    const float scoreSize = 34.0f;
    const float bestSize = 26.0f;
    const float scoreY = kPanelY + (kPanelHeight - (scoreSize + bestSize) * 1.15f) * 0.5f;
    const float scorePanel = panel(0);
    const std::string score = "Score: " + std::to_string(state.score);
    art_.font->draw(score, centred(scorePanel, art_.font->width(score, scoreSize)), scoreY, scoreSize, kHudColor);
    const std::string best = "Best: " + std::to_string(screen.bestScore);
    art_.font->draw(best, centred(scorePanel, art_.font->width(best, bestSize)), scoreY + scoreSize * 1.15f, bestSize,
                {kHudColor.r, kHudColor.g, kHudColor.b, 0.7f});

    // Lives can pile up past what fits as a row of icons, so one icon and a count.
    const std::string lives = "x " + std::to_string(state.lives);
    const float iconGap = 12.0f;
    const float iconSize = static_cast<float>(art_.lifeIcon->width());
    const float livesX = centred(panel(1), iconSize + iconGap + art_.font->width(lives, size));
    gfx::drawImage(*art_.lifeIcon, {livesX, kPanelY + (kPanelHeight - iconSize) * 0.5f, iconSize, iconSize});
    art_.font->draw(lives, livesX + iconSize + iconGap, textY, size, kHudColor);

    const std::string level = state.levelIndex < screen.levelCount
                                  ? "Level " + std::to_string(state.levelIndex + 1) + "/" + std::to_string(screen.levelCount)
                                  : levelLabel(state.levelIndex + 1, screen.levelCount);
    art_.font->draw(level, centred(panel(2), art_.font->width(level, size)), textY, size, kHudColor);

    const std::string help = "H - Help";
    float right = kFieldWidth - 40.0f - art_.font->width(help, size);
    art_.font->draw(help, right, textY, size, {1.0f, 1.0f, 1.0f, 0.6f});

    // Running effects: an icon with a bar for the time left, right to left before the help hint.
    const float icon = 44.0f;
    const float iconY = 22.0f;
    right -= spacing;
    for (int effect = 0; effect < kEffectCount; ++effect) {
        const float left = state.effectSeconds[effect];
        if (left <= 0.0f) {
            continue;
        }
        right -= icon;
        gfx::drawImage(*art_.powerUpImages[static_cast<int>(kEffectIcons[effect])], {right, iconY, icon, icon});
        gfx::fillRect({right, iconY + icon + 6.0f, icon, 5.0f}, {1.0f, 1.0f, 1.0f, 0.2f});
        gfx::fillRect({right, iconY + icon + 6.0f, icon * left / kEffectSeconds[effect], 5.0f}, kWhite);
        right -= 16.0f;
    }
}

void Hud::drawHelp() const {
    const gfx::Rect panel{360.0f, 110.0f, 1200.0f, 860.0f};
    gfx::fillRect({0.0f, 0.0f, kFieldWidth, kFieldHeight}, {0.0f, 0.0f, 0.0f, 0.55f});
    gfx::fillRect(panel, {0.13f, 0.09f, 0.05f, 0.96f});

    auto centred = [&](const std::string& text, float y, float size, const gfx::Color& color) {
        art_.font->draw(text, panel.x + (panel.w - art_.font->width(text, size)) * 0.5f, y, size, color);
    };
    centred("Brake The Bricks 2.0", panel.y + 30.0f, 66.0f, kMessageColor);
    centred("Left / Right - Move    Enter - Start / Pause", panel.y + 115.0f, 33.0f, kWhite);
    centred("Space - Launch / Fire lasers    M - Sound    F11 - Fullscreen    Esc - Menu", panel.y + 151.0f, 33.0f, kWhite);
    centred("Mouse: move, click - Launch / Fire    Gamepad: stick, A - Launch / Fire, Start - Pause", panel.y + 187.0f,
            30.0f, kWhite);

    const float icon = 64.0f;
    const float rowHeight = 108.0f;
    const int rows = (kPowerUpKindCount + 1) / 2;
    for (int kind = 0; kind < kPowerUpKindCount; ++kind) {
        const float x = panel.x + 80.0f + (kind / rows) * 560.0f;
        const float y = panel.y + 240.0f + (kind % rows) * rowHeight;
        gfx::drawImage(*art_.powerUpImages[kind], {x, y, icon, icon});
        const auto powerUp = static_cast<PowerUpKind>(kind);
        art_.font->draw(powerUpName(powerUp), x + icon + 24.0f, y - 8.0f, 44.0f, kMessageColor);
        art_.font->draw(powerUpDescription(powerUp), x + icon + 24.0f, y + 40.0f, 33.0f, kWhite);
    }

    if (kDebugKeys) {
        centred("Debug: Q clear level, W/E paddle size, R random power-up, 1-9 drop power-up", panel.y + 787.0f, 22.0f,
                {1.0f, 1.0f, 1.0f, 0.6f});
    }
    centred("H - Close help", panel.y + 817.0f, 22.0f, {1.0f, 1.0f, 1.0f, 0.6f});
}

}  // namespace btb
