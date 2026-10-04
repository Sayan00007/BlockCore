#include "blockcore/util/Config.hpp"
#include <fstream>
#include <sstream>
#include <algorithm>
#include <cctype>

namespace blockchain::util {

static inline void trim(std::string &s) {
    s.erase(s.begin(), std::find_if(s.begin(), s.end(), [](unsigned char ch) { return !std::isspace(ch); }));
    s.erase(std::find_if(s.rbegin(), s.rend(), [](unsigned char ch) { return !std::isspace(ch); }).base(), s.end());
}

bool Config::load(const std::filesystem::path& file_path) {
    std::lock_guard<std::mutex> lock(mutex_);
    
    std::ifstream file(file_path);
    if (!file.is_open()) {
        return false;
    }

    std::string line;
    while (std::getline(file, line)) {
        trim(line);
        if (line.empty() || line[0] == '#' || line[0] == ';') {
            continue; // Skip comments and empty lines
        }

        auto pos = line.find('=');
        if (pos != std::string::npos) {
            std::string key = line.substr(0, pos);
            std::string value = line.substr(pos + 1);
            trim(key);
            trim(value);
            settings_[key] = value;
        }
    }
    return true;
}

std::string Config::getString(const std::string& key, const std::string& default_val) const {
    std::lock_guard<std::mutex> lock(mutex_);
    if (overrides_.count(key)) {
        return overrides_.at(key);
    }
    if (settings_.count(key)) {
        return settings_.at(key);
    }
    return default_val;
}

int Config::getInt(const std::string& key, int default_val) const {
    std::string val = getString(key);
    if (val.empty()) {
        return default_val;
    }
    try {
        return std::stoi(val);
    } catch (...) {
        return default_val;
    }
}

bool Config::getBool(const std::string& key, bool default_val) const {
    std::string val = getString(key);
    if (val.empty()) {
        return default_val;
    }
    std::transform(val.begin(), val.end(), val.begin(), [](unsigned char c){ return static_cast<char>(std::tolower(c)); });
    if (val == "1" || val == "true" || val == "yes" || val == "on") return true;
    if (val == "0" || val == "false" || val == "no" || val == "off") return false;
    return default_val;
}

bool Config::hasKey(const std::string& key) const {
    std::lock_guard<std::mutex> lock(mutex_);
    return overrides_.count(key) > 0 || settings_.count(key) > 0;
}

void Config::setOverride(const std::string& key, const std::string& value) {
    std::lock_guard<std::mutex> lock(mutex_);
    overrides_[key] = value;
}

} // namespace blockchain::util
