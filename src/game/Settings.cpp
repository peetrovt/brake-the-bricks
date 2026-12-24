#include "game/Settings.h"

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <system_error>

namespace btb {
namespace {

constexpr const char* kSettingsFile = "settings.txt";

}  // namespace

SettingsFile::SettingsFile(const std::string& savePath) {
    if (!savePath.empty()) {
        path_ = (std::filesystem::path(savePath).parent_path() / kSettingsFile).string();
    }
}

Settings SettingsFile::load() const {
    Settings settings;
    if (path_.empty()) {
        return settings;
    }
    std::ifstream in(path_);
    std::string name;
    std::string value;
    while (in >> name >> value) {
        const int number = std::atoi(value.c_str());
        if (name == "music") {
            settings.musicVolume = std::clamp(number, 0, Settings::kMaxVolume);
        } else if (name == "sound") {
            settings.soundVolume = std::clamp(number, 0, Settings::kMaxVolume);
        } else if (name == "fullscreen") {
            settings.fullscreen = number != 0;
        } else if (name == "initials" && value.size() == 3 &&
                   std::all_of(value.begin(), value.end(), [](char c) { return c >= 'A' && c <= 'Z'; })) {
            settings.initials = value;
        }
    }
    return settings;
}

void SettingsFile::save(const Settings& settings) const {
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
        out << "music " << settings.musicVolume << '\n';
        out << "sound " << settings.soundVolume << '\n';
        out << "fullscreen " << (settings.fullscreen ? 1 : 0) << '\n';
        out << "initials " << settings.initials << '\n';
        if (!out.flush()) {
            out.close();
            std::filesystem::remove(temporary, error);
            return;
        }
    }
    std::filesystem::rename(temporary, path, error);
}

}  // namespace btb
