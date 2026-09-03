#pragma once

// ==============================================================================
// BlockCore — IStorageEngine (Abstract Storage Interface)
// ==============================================================================
//
// Polymorphic interface for the persistence layer.
// Allows seamless swapping of backends:
//   - BinaryBlockStorage (production WAL-based file storage)
//   - MemoryStorage (in-memory mock for unit testing / CI)
//   - Future: LevelDB, RocksDB, SQLite backends
//
// Concurrency contract:
//   - Implementations must be thread-safe internally
//   - The storage_write_queue (SPSC) serializes most writes
//   - Reads may come from any thread
//
// ==============================================================================

#include "blockcore/core/Block.hpp"
#include "blockcore/core/Result.hpp"
#include "blockcore/core/Types.hpp"

#include <memory>
#include <optional>
#include <span>
#include <vector>
#include <unordered_map>

namespace blockchain::core {

// ==============================================================================
// IStorageEngine — Abstract Base
// ==============================================================================

class IStorageEngine {
public:
    virtual ~IStorageEngine() = default;

    // Non-copyable, non-movable (polymorphic base)
    IStorageEngine(const IStorageEngine&) = delete;
    IStorageEngine& operator=(const IStorageEngine&) = delete;
    IStorageEngine(IStorageEngine&&) = delete;
    IStorageEngine& operator=(IStorageEngine&&) = delete;

    // =========================================================================
    // Lifecycle
    // =========================================================================

    /// Open/initialize the storage backend
    /// @param path  Filesystem path for file-based backends (ignored by MemoryStorage)
    [[nodiscard]] virtual auto open(std::string_view path) -> VoidResult = 0;

    /// Close the storage backend, flushing all pending writes
    virtual void close() = 0;

    /// Check if the storage is open and ready
    [[nodiscard]] virtual auto isOpen() const noexcept -> bool = 0;

    // =========================================================================
    // Block Storage
    // =========================================================================

    /// Store a block (serialized to disk or memory)
    /// @param block   The block to store (shared ownership with the chain)
    /// @param height  The block's height in the chain
    [[nodiscard]] virtual auto storeBlock(const SharedBlock& block,
                                          BlockHeight height) -> VoidResult = 0;

    /// Retrieve a block by its hash
    [[nodiscard]] virtual auto loadBlock(const Hash256& hash)
        -> Result<SharedBlock> = 0;

    /// Retrieve a block by its height
    [[nodiscard]] virtual auto loadBlockByHeight(BlockHeight height)
        -> Result<SharedBlock> = 0;

    /// Check if a block exists in storage
    [[nodiscard]] virtual auto hasBlock(const Hash256& hash) const noexcept -> bool = 0;

    /// Get the height of the last stored block (-1 if empty)
    [[nodiscard]] virtual auto lastBlockHeight() const -> std::optional<BlockHeight> = 0;

    // =========================================================================
    // UTXO Set Persistence (optional — in-memory fallback is acceptable)
    // =========================================================================

    /// Persist the UTXO set snapshot (for fast restart)
    [[nodiscard]] virtual auto storeUtxoSet(
        const std::unordered_map<TxOutPoint, UtxoEntry, TxOutPointHash>& utxo_set)
        -> VoidResult {
        // Default: no-op (UTXO set rebuilt from blocks on startup)
        (void)utxo_set;
        return {};
    }

    /// Load a persisted UTXO set snapshot
    [[nodiscard]] virtual auto loadUtxoSet()
        -> Result<std::unordered_map<TxOutPoint, UtxoEntry, TxOutPointHash>> {
        return makeError(ErrorCode::kNotImplemented, "UTXO persistence not supported");
    }

    // =========================================================================
    // Metadata
    // =========================================================================

    /// Store a key-value metadata entry (e.g., chain tip hash, last sync height)
    [[nodiscard]] virtual auto storeMetadata(std::string_view key,
                                              ByteSpan value) -> VoidResult = 0;

    /// Load a metadata entry by key
    [[nodiscard]] virtual auto loadMetadata(std::string_view key) -> Result<ByteVec> = 0;

    // =========================================================================
    // Maintenance
    // =========================================================================

    /// Flush all pending writes to durable storage
    [[nodiscard]] virtual auto flush() -> VoidResult = 0;

    /// Compact storage (defragment, reclaim space)
    [[nodiscard]] virtual auto compact() -> VoidResult {
        return {};  // Default: no-op
    }

protected:
    IStorageEngine() = default;
};

}  // namespace blockchain::core
