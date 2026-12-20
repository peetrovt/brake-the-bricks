#include "Hud.h"

#include "Level.h"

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

constexpr gfx::Rect kMenuPanel{660.0f, 330.0f, 600.0f, 420.0f};

gfx::Rect menuButton(int choice) {
    return {kMenuPanel.x + 100.0f, kMenuPanel.y + 190.0f + choice * 90.0f, kMenuPanel.w - 200.0f, 70.0f};
}

const gfx::Color kMessageColor{1.0f, 0.82f, 0.42f, 1.0f};
const gfx::Color kHudColor{0.99f, 0.87f, 0.58f, 1.0f};
const gfx::Color kWhite{1.0f, 1.0f, 1.0f, 1.0f};

}  // namespace

void Hud::draw(const GameState& state, const Screen& screen, float bannerSeconds) const {
    if (state.phase == Phase::Ready || state.phase == Phase::LevelComplete || state.phase == Phase::GameOver ||
        state.phase == Phase::Won) {
        drawBanner(screen.message, bannerSeconds);
        if ((state.phase == Phase::GameOver || state.phase == Phase::Won) && screen.newBest) {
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
    drawPanels(state, screen.bestScore);
    if (screen.helpVisible) {
        drawHelp();
    }
    if (screen.menu != Menu::None) {
        drawMenu(state, screen);
    }
}

int Hud::menuChoiceAt(float x, float y) {
    for (int i = 0; i < 2; ++i) {
        const gfx::Rect button = menuButton(i);
        if (x >= button.x && x < button.x + button.w && y >= button.y && y < button.y + button.h) {
            return i;
        }
    }
    return -1;
}

void Hud::drawMenu(const GameState& state, const Screen& screen) const {
    const gfx::Rect& panel = kMenuPanel;
    gfx::fillRect({0.0f, 0.0f, kFieldWidth, kFieldHeight}, {0.0f, 0.0f, 0.0f, 0.55f});
    gfx::fillRect(panel, {0.13f, 0.09f, 0.05f, 0.96f});

    auto centred = [&](const std::string& text, float y, float size, const gfx::Color& color) {
        art_.font->draw(text, panel.x + (panel.w - art_.font->width(text, size)) * 0.5f, y, size, color);
    };
    const bool start = screen.menu == Menu::Start;
    std::string note;
    if (start) {
        note = "Saved game: level " + std::to_string(state.levelIndex + 1) + ", score " + std::to_string(state.score) +
               ", lives " + std::to_string(state.lives);
    } else if (state.phase != Phase::GameOver && state.phase != Phase::Won) {
        note = "Your game will be saved.";
    }
    centred(start ? "Welcome back" : "Quit the game?", panel.y + 40.0f, 60.0f, kMessageColor);
    centred(note, panel.y + 120.0f, 30.0f, {1.0f, 1.0f, 1.0f, 0.6f});

    const char* options[] = {start ? "Continue" : "Resume", start ? "New game" : "Quit"};
    for (int i = 0; i < 2; ++i) {
        const gfx::Rect button = menuButton(i);
        const bool selected = i == screen.menuChoice;
        gfx::fillRect(button, selected ? gfx::Color{0.45f, 0.32f, 0.15f, 1.0f} : gfx::Color{1.0f, 1.0f, 1.0f, 0.08f});
        const float size = 42.0f;
        art_.font->draw(options[i], button.x + (button.w - art_.font->width(options[i], size)) * 0.5f,
                    button.y + (button.h - size * 1.15f) * 0.5f, size, selected ? kMessageColor : kWhite);
    }
    centred(std::string("Up / Down - Choose    Enter - Confirm    Esc - ") + (start ? "Quit" : "Back"),
            panel.y + 380.0f, 22.0f, {1.0f, 1.0f, 1.0f, 0.6f});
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

void Hud::drawPanels(const GameState& state, int bestScore) const {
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
    const std::string best = "Best: " + std::to_string(bestScore);
    art_.font->draw(best, centred(scorePanel, art_.font->width(best, bestSize)), scoreY + scoreSize * 1.15f, bestSize,
                {kHudColor.r, kHudColor.g, kHudColor.b, 0.7f});

    // Lives can pile up past what fits as a row of icons, so one icon and a count.
    const std::string lives = "x " + std::to_string(state.lives);
    const float iconGap = 12.0f;
    const float iconSize = static_cast<float>(art_.lifeIcon->width());
    const float livesX = centred(panel(1), iconSize + iconGap + art_.font->width(lives, size));
    gfx::drawImage(*art_.lifeIcon, {livesX, kPanelY + (kPanelHeight - iconSize) * 0.5f, iconSize, iconSize});
    art_.font->draw(lives, livesX + iconSize + iconGap, textY, size, kHudColor);

    const std::string level = "Level " + std::to_string(state.levelIndex + 1) + "/" + std::to_string(levels().size());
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
    centred("Space - Launch / Fire lasers    M - Sound    F11 - Fullscreen    Esc - Quit", panel.y + 151.0f, 33.0f, kWhite);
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
