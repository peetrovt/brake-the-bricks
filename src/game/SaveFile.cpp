#include "game/SaveFile.h"


#include <cstddef>
#include <filesystem>
#include <fstream>
#include <limits>
#include <system_error>
#include <utility>

namespace btb {
namespace {

constexpr const char* kSaveHeader = "brake-the-bricks-save";
constexpr const char* kBestScoreFile = "best.txt";
constexpr int kSaveVersion = 5;
constexpr int kEffectsInVersion1 = 3;  // before the sticky paddle
constexpr int kBrickSpeedSince = 3;     // the moving bricks
constexpr int kHealTimeSince = 4;       // the healing bricks
constexpr int kLevelStartScoreSince = 5;

}  // namespace

SaveFile::SaveFile(std::string path) : path_(std::move(path)) {
    if (!path_.empty()) {
        bestScorePath_ = (std::filesystem::path(path_).parent_path() / kBestScoreFile).string();
    }
}

// The save file is plain text: a header line, then one line per value or object.
// Only what the rules depend on is kept; animations and particles start afresh.
void SaveFile::save(const GameState& state) const {
    if (path_.empty()) {
        return;
    }
    std::error_code error;
    if (state.phase == Phase::GameOver || state.phase == Phase::Won) {
        std::filesystem::remove(path_, error);
        return;
    }

    const std::filesystem::path path(path_);
    std::filesystem::create_directories(path.parent_path(), error);
    // Written next to the save and renamed over it, so a crash mid-write cannot leave half a file.
    const std::filesystem::path temporary = path.string() + ".tmp";
    {
        std::ofstream out(temporary);
        out.precision(std::numeric_limits<float>::max_digits10);
        out << kSaveHeader << ' ' << kSaveVersion << '\n';
        out << "state " << static_cast<int>(state.phase) << '\n';
        out << "level " << state.levelIndex << '\n';
        out << "lives " << state.lives << '\n';
        out << "score " << state.score << '\n';
        out << "level_start_score " << state.levelStartScore << '\n';
        out << "paddle " << state.player.centerX() << ' ' << static_cast<int>(state.player.size()) << '\n';
        out << "effects";
        for (float seconds : state.effectSeconds) {
            out << ' ' << seconds;
        }
        out << '\n';
        out << "laser_cooldown " << state.laserCooldown << '\n';
        out << "combo " << state.comboCount << ' ' << state.comboSeconds << '\n';
        out << "balls " << state.balls.size() << '\n';
        for (const Ball& ball : state.balls) {
            out << ball.x << ' ' << ball.y << ' ' << ball.dx << ' ' << ball.dy << ' ' << ball.stuck << ' '
                << ball.stuckOffset << '\n';
        }
        out << "bricks " << state.bricks.size() << '\n';
        for (const Brick& brick : state.bricks) {
            out << brick.x << ' ' << brick.y << ' ' << static_cast<int>(brick.type) << ' ' << brick.variant << ' '
                << brick.hitsLeft << ' ' << brick.vx << ' ' << brick.healSeconds << '\n';
        }
        out << "powerups " << state.powerUps.size() << '\n';
        for (const PowerUp& powerUp : state.powerUps) {
            out << powerUp.x << ' ' << powerUp.y << ' ' << powerUp.speed << ' ' << static_cast<int>(powerUp.kind)
                << '\n';
        }
        out << "lasers " << state.lasers.size() << '\n';
        for (const Laser& laser : state.lasers) {
            out << laser.x << ' ' << laser.y << '\n';
        }
        if (!out.flush()) {
            out.close();
            std::filesystem::remove(temporary, error);
            return;
        }
    }
    std::filesystem::rename(temporary, path, error);
}

std::optional<GameState> SaveFile::load(int levelCount) const {
    if (path_.empty()) {
        return std::nullopt;
    }
    std::ifstream in(path_);
    if (!in) {
        return std::nullopt;
    }

    // Each line starts with a name; a different one than expected fails the stream.
    auto expect = [&in](const char* name) {
        std::string word;
        if (in >> word && word != name) {
            in.setstate(std::ios::failbit);
        }
        return static_cast<bool>(in);
    };
    auto count = [&](const char* name) {
        size_t n = 0;
        if (expect(name) && !(in >> n && n <= 10000)) {
            in.setstate(std::ios::failbit);
        }
        return in ? n : 0;
    };

    int version = 0;
    if (!(expect(kSaveHeader) && in >> version) || version < 1 || version > kSaveVersion) {
        return std::nullopt;
    }
    int state = 0;
    int level = 0;
    int lives = 0;
    int score = 0;
    float paddleX = 0.0f;
    int paddleSize = 0;
    std::array<float, kEffectCount> effects{};
    float laserCooldown = 0.0f;
    int combo = 0;
    float comboSeconds = 0.0f;
    expect("state") && in >> state;
    expect("level") && in >> level;
    expect("lives") && in >> lives;
    expect("score") && in >> score;
    int levelStartScore = score;
    if (version >= kLevelStartScoreSince) {
        expect("level_start_score") && in >> levelStartScore;
    }
    expect("paddle") && in >> paddleX >> paddleSize;
    if (expect("effects")) {
        const int saved = version == 1 ? kEffectsInVersion1 : kEffectCount;
        for (int effect = 0; effect < saved; ++effect) {
            in >> effects[effect];
        }
    }
    expect("laser_cooldown") && in >> laserCooldown;
    expect("combo") && in >> combo >> comboSeconds;

    std::vector<Ball> balls(count("balls"));
    for (Ball& ball : balls) {
        in >> ball.x >> ball.y >> ball.dx >> ball.dy >> ball.stuck >> ball.stuckOffset;
    }
    std::vector<Brick> bricks(count("bricks"));
    for (Brick& brick : bricks) {
        int type = 0;
        in >> brick.x >> brick.y >> type >> brick.variant >> brick.hitsLeft;
        if (version >= kBrickSpeedSince) {
            in >> brick.vx;
        }
        if (version >= kHealTimeSince) {
            in >> brick.healSeconds;
        }
        if (!in || type < 0 || type >= kBrickTypeCount) {
            in.setstate(std::ios::failbit);
            break;
        }
        brick.type = static_cast<BrickType>(type);
        brick.hitSeconds = -1.0f;
        if (brick.variant < 0 || brick.variant >= brickVariants(brick.type) || brick.hitsLeft < 1 ||
            brick.hitsLeft > brickMaxHits(brick.type)) {
            in.setstate(std::ios::failbit);
            break;
        }
    }
    std::vector<PowerUp> powerUps(count("powerups"));
    for (PowerUp& powerUp : powerUps) {
        int kind = 0;
        in >> powerUp.x >> powerUp.y >> powerUp.speed >> kind;
        if (!in || kind < 0 || kind >= kPowerUpKindCount) {
            in.setstate(std::ios::failbit);
            break;
        }
        powerUp.kind = static_cast<PowerUpKind>(kind);
    }
    std::vector<Laser> lasers(count("lasers"));
    for (Laser& laser : lasers) {
        in >> laser.x >> laser.y;
    }

    const auto restored = static_cast<Phase>(state);
    const bool resumable = restored == Phase::Ready || restored == Phase::Playing || restored == Phase::Paused ||
                           restored == Phase::LifeLost || restored == Phase::LevelComplete;
    if (!in || !resumable || level < 0 || level >= levelCount || lives < 1 || combo < 0 ||
        paddleSize < 0 || paddleSize > static_cast<int>(PaddleSize::Wide) ||
        (balls.empty() && restored != Phase::LevelComplete)) {
        return std::nullopt;
    }

    GameState loaded;
    loaded.phase = restored;
    loaded.levelIndex = level;
    loaded.lives = lives;
    loaded.score = score;
    loaded.levelStartScore = levelStartScore;
    loaded.player.restore(paddleX, static_cast<PaddleSize>(paddleSize));
    loaded.effectSeconds = effects;
    loaded.laserCooldown = laserCooldown;
    loaded.comboCount = combo;
    loaded.comboSeconds = comboSeconds;
    loaded.balls = std::move(balls);
    loaded.bricks = std::move(bricks);
    loaded.powerUps = std::move(powerUps);
    loaded.lasers = std::move(lasers);
    return loaded;
}

// The best score file holds just the number.
int SaveFile::loadBestScore() const {
    if (bestScorePath_.empty()) {
        return 0;
    }
    std::ifstream in(bestScorePath_);
    int best = 0;
    return in >> best && best > 0 ? best : 0;
}

void SaveFile::saveBestScore(int score) const {
    if (bestScorePath_.empty() || score <= 0) {
        return;
    }
    const std::filesystem::path path(bestScorePath_);
    std::error_code error;
    std::filesystem::create_directories(path.parent_path(), error);
    // Written next to the file and renamed over it, like the save.
    const std::filesystem::path temporary = path.string() + ".tmp";
    {
        std::ofstream out(temporary);
        out << score << '\n';
        if (!out.flush()) {
            out.close();
            std::filesystem::remove(temporary, error);
            return;
        }
    }
    std::filesystem::rename(temporary, path, error);
}

}  // namespace btb
