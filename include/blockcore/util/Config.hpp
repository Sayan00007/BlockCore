#pragma once

#include <string>
#include <map>
#include <filesystem>
#include <optional>
#include <mutex>

namespace blockchain::util {

class Config {
public:
    static Config& instance() {
        static Config config;
        return config;
    }

    // Load from blockcore.conf file
    bool load(const std::filesystem::path& file_path);

    // Get a string value
    std::string getString(const std::string& key, const std::string& default_val = "") const;

    // Get an integer value
    int getInt(const std::string& key, int default_val = 0) const;

    // Get a boolean value (1, true, yes)
    bool getBool(const std::string& key, bool default_val = false) const;

    // Check if a key exists
    bool hasKey(const std::string& key) const;

    // Override a specific setting (used for CLI overrides)
    void setOverride(const std::string& key, const std::string& value);

private:
    Config() = default;
    
    std::map<std::string, std::string> settings_;
    std::map<std::string, std::string> overrides_;
    mutable std::mutex mutex_;
};

} // namespace blockchain::util
