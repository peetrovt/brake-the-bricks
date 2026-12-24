#pragma once

#include <string>

namespace btb {

// What the player chose in the settings menu.
struct Settings {
    static constexpr int kMaxVolume = 10;

    int musicVolume = kMaxVolume;  // 0 .. kMaxVolume
    int soundVolume = kMaxVolume;  // the sound effects
    bool fullscreen = false;
    std::string initials = "AAA";  // the last ones entered for a high score, offered again next time
};

// settings.txt next to the save file: one "name value" line per setting.
class SettingsFile {
public:
    // An empty save path turns this off: the defaults are used and nothing is written.
    explicit SettingsFile(const std::string& savePath);

    // The defaults for anything missing or unreadable.
    Settings load() const;
    void save(const Settings& settings) const;

private:
    std::string path_;
};

}  // namespace btb
