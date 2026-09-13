#pragma once

// ==============================================================================
// BlockCore — LevelDbStorage
// ==============================================================================
//
// LevelDB-backed persistent storage engine.
// Implements IStorageEngine.
//
// ==============================================================================

#include "blockcore/storage/IStorageEngine.hpp"

// Forward declaration for leveldb pointer to avoid exposing headers
namespace leveldb {
class DB;
}

namespace blockchain::storage {

class LevelDbStorage : public core::IStorageEngine {
public:
    LevelDbStorage();
    ~LevelDbStorage() override;

    // Non-copyable, non-movable
    LevelDbStorage(const LevelDbStorage&) = delete;
    LevelDbStorage& operator=(const LevelDbStorage&) = delete;
    LevelDbStorage(LevelDbStorage&&) = delete;
    LevelDbStorage& operator=(LevelDbStorage&&) = delete;

    [[nodiscard]] auto open(std::string_view path) -> VoidResult override;
    void close() override;
    [[nodiscard]] auto isOpen() const noexcept -> bool override;

    [[nodiscard]] auto storeBlock(const core::SharedBlock& block,
                                  BlockHeight height) -> VoidResult override;

    [[nodiscard]] auto loadBlock(const Hash256& hash) -> Result<core::SharedBlock> override;
    [[nodiscard]] auto loadBlockByHeight(BlockHeight height) -> Result<core::SharedBlock> override;
    [[nodiscard]] auto hasBlock(const Hash256& hash) const noexcept -> bool override;
    [[nodiscard]] auto lastBlockHeight() const -> std::optional<BlockHeight> override;

    [[nodiscard]] auto applyUtxoDiff(
        const std::vector<std::pair<core::TxOutPoint, core::UtxoEntry>>& added,
        const std::vector<core::TxOutPoint>& removed) -> VoidResult override;

    [[nodiscard]] auto loadUtxoSet()
        -> Result<std::unordered_map<core::TxOutPoint, core::UtxoEntry, core::TxOutPointHash>> override;

    [[nodiscard]] auto storeMetadata(std::string_view key, ByteSpan value) -> VoidResult override;
    [[nodiscard]] auto loadMetadata(std::string_view key) -> Result<ByteVec> override;

    [[nodiscard]] auto flush() -> VoidResult override;
    [[nodiscard]] auto compact() -> VoidResult override;

private:
    leveldb::DB* db_ = nullptr;
    bool is_open_ = false;
};

} // namespace blockchain::storage
