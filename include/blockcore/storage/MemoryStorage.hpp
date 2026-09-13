#pragma once

// ==============================================================================
// BlockCore — MemoryStorage (In-Memory IStorageEngine)
// ==============================================================================
//
// Thread-safe in-memory storage backend for unit tests and development.
// All data is lost on process exit. No disk I/O.
//
// ==============================================================================

#include "blockcore/core/Block.hpp"
#include "blockcore/storage/IStorageEngine.hpp"

#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

namespace blockchain::core {

class MemoryStorage : public IStorageEngine {
public:
    MemoryStorage() = default;
    ~MemoryStorage() override { close(); }

    // Non-copyable, non-movable
    MemoryStorage(const MemoryStorage&) = delete;
    MemoryStorage& operator=(const MemoryStorage&) = delete;
    MemoryStorage(MemoryStorage&&) = delete;
    MemoryStorage& operator=(MemoryStorage&&) = delete;

    // --- Lifecycle ---
    [[nodiscard]] auto open(std::string_view path) -> VoidResult override;
    void close() override;
    [[nodiscard]] auto isOpen() const noexcept -> bool override;

    // --- Block Storage ---
    [[nodiscard]] auto storeBlock(const SharedBlock& block,
                                  BlockHeight height) -> VoidResult override;
    [[nodiscard]] auto loadBlock(const Hash256& hash)
        -> Result<SharedBlock> override;
    [[nodiscard]] auto loadBlockByHeight(BlockHeight height)
        -> Result<SharedBlock> override;
    [[nodiscard]] auto hasBlock(const Hash256& hash) const noexcept -> bool override;
    [[nodiscard]] auto lastBlockHeight() const -> std::optional<BlockHeight> override;

    // --- UTXO ---
    [[nodiscard]] auto applyUtxoDiff(
        const std::vector<std::pair<TxOutPoint, UtxoEntry>>& added,
        const std::vector<TxOutPoint>& removed) -> VoidResult override;

    // --- Metadata ---
    [[nodiscard]] auto storeMetadata(std::string_view key,
                                      ByteSpan value) -> VoidResult override;
    [[nodiscard]] auto loadMetadata(std::string_view key) -> Result<ByteVec> override;

    // --- Maintenance ---
    [[nodiscard]] auto flush() -> VoidResult override;

private:
    mutable std::mutex mutex_;
    bool is_open_{false};

    std::unordered_map<Hash256, SharedBlock, Hash256Hash> blocks_by_hash_;
    std::vector<SharedBlock> blocks_by_height_;
    std::unordered_map<std::string, ByteVec> metadata_;
};

}  // namespace blockchain::core
