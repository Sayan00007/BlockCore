#pragma once

#include "blockcore/core/Types.hpp"
#include <unordered_map>
#include <optional>

namespace blockchain::core {

class Checkpoints {
public:
    static const std::unordered_map<BlockHeight, Hash256>& getCheckpoints() {
        static const std::unordered_map<BlockHeight, Hash256> checkpoints = {
            // Hardcoded checkpoints will go here.
            // Example: { 100, Hash256::fromHex("0000000000...").value() }
            // For now, it's empty as we haven't launched the mainnet.
        };
        return checkpoints;
    }

    /// Check if a given height has a checkpoint, and if so, return the expected hash
    static std::optional<Hash256> getExpectedHash(BlockHeight height) {
        const auto& checkpoints = getCheckpoints();
        auto it = checkpoints.find(height);
        if (it != checkpoints.end()) {
            return it->second;
        }
        return std::nullopt;
    }

    /// Helper to determine if we can skip signature validation
    static bool isBeforeLastCheckpoint(BlockHeight height) {
        const auto& checkpoints = getCheckpoints();
        if (checkpoints.empty()) return false;
        
        BlockHeight last_checkpoint_height = 0;
        for (const auto& [h, _] : checkpoints) {
            if (h > last_checkpoint_height) last_checkpoint_height = h;
        }
        
        return height < last_checkpoint_height;
    }
};

} // namespace blockchain::core
