#pragma once

#include <string>
#include <vector>

namespace btb {

struct HighScore {
    int score = 0;
    int level = 0;  // the level the game ended on, from 1; 0 if not known (a score from the old best.txt)
    std::string initials;
    std::string date;  // YYYY-MM-DD, empty if not known
};

constexpr int kMaxHighScores = 10;
constexpr int kInitialsLength = 3;

// Whether `score` would make the table (best first, at most kMaxHighScores).
bool qualifies(const std::vector<HighScore>& table, int score);
// Puts `entry` in its place, below equal scores, and drops the eleventh. Returns its rank from 0.
int insertHighScore(std::vector<HighScore>& table, const HighScore& entry);
// Today's date as YYYY-MM-DD.
std::string today();

// scores.txt next to the save file: a header line, then "score level initials date" per line, best first.
class HighScoreFile {
public:
    // An empty save path turns this off.
    explicit HighScoreFile(const std::string& savePath);

    // Empty if there is no table yet. Without scores.txt, the number in an older game's best.txt becomes the first
    // entry; best.txt itself is left as it is.
    std::vector<HighScore> load() const;
    void save(const std::vector<HighScore>& table) const;

private:
    std::string path_;
    std::string oldBestPath_;
};

}  // namespace btb
