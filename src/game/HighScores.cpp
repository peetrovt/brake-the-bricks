#include "game/HighScores.h"

#include <algorithm>
#include <cctype>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <system_error>

namespace btb {
namespace {

constexpr const char* kScoresFile = "scores.txt";
constexpr const char* kOldBestFile = "best.txt";
constexpr const char* kHeader = "brake-the-bricks-scores";
constexpr int kVersion = 1;
constexpr const char* kUnknown = "-";  // written for an unknown date

bool validInitials(const std::string& initials) {
    return initials.size() == static_cast<size_t>(kInitialsLength) &&
           std::all_of(initials.begin(), initials.end(),
                       [](char c) { return (c >= 'A' && c <= 'Z') || c == '-'; });
}

}  // namespace

bool qualifies(const std::vector<HighScore>& table, int score) {
    return score > 0 && (table.size() < static_cast<size_t>(kMaxHighScores) || score > table.back().score);
}

int insertHighScore(std::vector<HighScore>& table, const HighScore& entry) {
    const auto place = std::find_if(table.begin(), table.end(), [&](const HighScore& h) { return h.score < entry.score; });
    const auto rank = static_cast<int>(place - table.begin());
    table.insert(place, entry);
    if (table.size() > static_cast<size_t>(kMaxHighScores)) {
        table.resize(kMaxHighScores);
    }
    return rank;
}

std::string today() {
    const std::time_t now = std::time(nullptr);
    std::tm local{};
#ifdef _WIN32
    localtime_s(&local, &now);
#else
    localtime_r(&now, &local);
#endif
    char text[16];
    std::strftime(text, sizeof text, "%Y-%m-%d", &local);
    return text;
}

HighScoreFile::HighScoreFile(const std::string& savePath) {
    if (!savePath.empty()) {
        const std::filesystem::path dir = std::filesystem::path(savePath).parent_path();
        path_ = (dir / kScoresFile).string();
        oldBestPath_ = (dir / kOldBestFile).string();
    }
}

std::vector<HighScore> HighScoreFile::load() const {
    std::vector<HighScore> table;
    if (path_.empty()) {
        return table;
    }
    std::ifstream in(path_);
    if (!in) {
        std::ifstream old(oldBestPath_);
        int best = 0;
        if (old >> best && best > 0) {
            table.push_back({best, 0, "---", ""});
        }
        return table;
    }
    std::string header;
    int version = 0;
    if (!(in >> header >> version) || header != kHeader || version != kVersion) {
        return table;
    }
    HighScore entry;
    while (table.size() < static_cast<size_t>(kMaxHighScores) && in >> entry.score >> entry.level >> entry.initials >> entry.date) {
        if (entry.score <= 0 || entry.level < 0 || !validInitials(entry.initials)) {
            break;
        }
        if (entry.date == kUnknown) {
            entry.date.clear();
        }
        insertHighScore(table, entry);  // keeps the order even if the file was edited by hand
    }
    return table;
}

void HighScoreFile::save(const std::vector<HighScore>& table) const {
    if (path_.empty()) {
        return;
    }
    const std::filesystem::path path(path_);
    std::error_code error;
    std::filesystem::create_directories(path.parent_path(), error);
    // Written next to the file and renamed over it, like the save.
    const std::filesystem::path temporary = path.string() + ".tmp";
    {
        std::ofstream out(temporary);
        out << kHeader << ' ' << kVersion << '\n';
        for (const HighScore& entry : table) {
            out << entry.score << ' ' << entry.level << ' ' << entry.initials << ' '
                << (entry.date.empty() ? kUnknown : entry.date) << '\n';
        }
        if (!out.flush()) {
            out.close();
            std::filesystem::remove(temporary, error);
            return;
        }
    }
    std::filesystem::rename(temporary, path, error);
}

}  // namespace btb
