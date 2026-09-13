#include "blockcore/storage/LevelDbStorage.hpp"
#include "blockcore/util/Logger.hpp"

#include <leveldb/db.h>
#include <leveldb/write_batch.h>
#include <leveldb/options.h>

#include <cstring>
#include <filesystem>

namespace blockchain::storage {

using namespace core;

// ==============================================================================
// Serialization Helpers
// ==============================================================================

template<typename T>
static void writeLittleEndian(void* dest, T val) {
    auto* p = reinterpret_cast<std::uint8_t*>(dest);
    for (std::size_t i = 0; i < sizeof(T); ++i) {
        p[i] = static_cast<std::uint8_t>((val >> (i * 8)) & 0xFF);
    }
}

template<typename T>
static auto readLittleEndian(const void* src) -> T {
    auto* p = reinterpret_cast<const std::uint8_t*>(src);
    T val = 0;
    for (std::size_t i = 0; i < sizeof(T); ++i) {
        val |= (static_cast<T>(p[i]) << (i * 8));
    }
    return val;
}

// ==============================================================================
// Key Generators
// ==============================================================================

static auto makeBlockKey(const Hash256& hash) -> std::string {
    std::string key = "b";
    key.append(reinterpret_cast<const char*>(hash.data()), hash.size());
    return key;
}

static auto makeHeightKey(BlockHeight height) -> std::string {
    std::string key = "h";
    char buf[8];
    writeLittleEndian(buf, height);
    key.append(buf, sizeof(buf));
    return key;
}

static auto makeMetadataKey(std::string_view meta_key) -> std::string {
    return "m" + std::string(meta_key);
}

static auto makeUtxoKey(const TxOutPoint& outpoint) -> std::string {
    std::string key = "u";
    // TxOutPoint has a Hash256 (32 bytes) and index (4 bytes)
    key.append(reinterpret_cast<const char*>(outpoint.tx_hash.data()), outpoint.tx_hash.size());
    char buf[4];
    writeLittleEndian(buf, outpoint.output_index);
    key.append(buf, sizeof(buf));
    return key;
}

// ==============================================================================
// LevelDbStorage Implementation
// ==============================================================================

LevelDbStorage::LevelDbStorage() = default;

LevelDbStorage::~LevelDbStorage() {
    close();
}

auto LevelDbStorage::open(std::string_view path) -> VoidResult {
    if (is_open_) {
        return makeError(ErrorCode::kUnknown, "Storage already open");
    }

    std::filesystem::create_directories(path);

    leveldb::Options options;
    options.create_if_missing = true;
    options.compression = leveldb::kSnappyCompression;
    options.write_buffer_size = 64 * 1024 * 1024; // 64MB

    leveldb::Status status = leveldb::DB::Open(options, std::string(path), &db_);
    if (!status.ok()) {
        return makeError(ErrorCode::kStorageWriteFailed, "Failed to open LevelDB: " + status.ToString());
    }

    is_open_ = true;
    return {};
}

void LevelDbStorage::close() {
    if (is_open_) {
        delete db_;
        db_ = nullptr;
        is_open_ = false;
    }
}

auto LevelDbStorage::isOpen() const noexcept -> bool {
    return is_open_;
}

auto LevelDbStorage::storeBlock(const SharedBlock& block, BlockHeight height) -> VoidResult {
    if (!is_open_) return makeError(ErrorCode::kStorageWriteFailed, "Database not open");

    ByteVec serialized_block;
    block->serialize(serialized_block);

    leveldb::WriteBatch batch;
    
    // Store Block
    batch.Put(makeBlockKey(block->hash()), 
              leveldb::Slice(reinterpret_cast<const char*>(serialized_block.data()), serialized_block.size()));
    
    // Store Height Index
    const auto& hash = block->hash();
    batch.Put(makeHeightKey(height), 
              leveldb::Slice(reinterpret_cast<const char*>(hash.data()), hash.size()));
              
    // Update LastBlockHeight Metadata
    char height_buf[8];
    writeLittleEndian(height_buf, height);
    batch.Put(makeMetadataKey("last_height"), leveldb::Slice(height_buf, sizeof(height_buf)));

    leveldb::WriteOptions write_options;
    write_options.sync = true;
    
    leveldb::Status s = db_->Write(write_options, &batch);
    if (!s.ok()) {
        return makeError(ErrorCode::kStorageWriteFailed, "Failed to store block: " + s.ToString());
    }

    return {};
}

auto LevelDbStorage::loadBlock(const Hash256& hash) -> Result<SharedBlock> {
    if (!is_open_) return makeError(ErrorCode::kStorageWriteFailed, "Database not open");

    std::string value;
    leveldb::Status s = db_->Get(leveldb::ReadOptions(), makeBlockKey(hash), &value);
    
    if (s.IsNotFound()) {
        return makeError(ErrorCode::kNotFound, "Block not found");
    } else if (!s.ok()) {
        return makeError(ErrorCode::kStorageWriteFailed, "Error reading block: " + s.ToString());
    }

    auto span = ByteSpan(reinterpret_cast<const std::byte*>(value.data()), value.size());
    auto res = Block::deserialize(span);
    if (!res) {
        return std::unexpected(res.error());
    }

    return std::make_shared<const Block>(std::move(res.value()));
}

auto LevelDbStorage::loadBlockByHeight(BlockHeight height) -> Result<SharedBlock> {
    if (!is_open_) return makeError(ErrorCode::kStorageWriteFailed, "Database not open");

    std::string hash_val;
    leveldb::Status s = db_->Get(leveldb::ReadOptions(), makeHeightKey(height), &hash_val);
    
    if (s.IsNotFound()) {
        return makeError(ErrorCode::kNotFound, "Block height not found");
    } else if (!s.ok()) {
        return makeError(ErrorCode::kStorageWriteFailed, "Error reading height index: " + s.ToString());
    }

    if (hash_val.size() != 32) {
        return makeError(ErrorCode::kDeserializationFailed, "Invalid hash size in index");
    }

    Hash256 hash;
    std::memcpy(hash.data(), hash_val.data(), 32);

    return loadBlock(hash);
}

auto LevelDbStorage::hasBlock(const Hash256& hash) const noexcept -> bool {
    if (!is_open_) return false;
    
    std::string value;
    leveldb::Status s = db_->Get(leveldb::ReadOptions(), makeBlockKey(hash), &value);
    return s.ok();
}

auto LevelDbStorage::lastBlockHeight() const -> std::optional<BlockHeight> {
    if (!is_open_) return std::nullopt;

    std::string value;
    leveldb::Status s = db_->Get(leveldb::ReadOptions(), makeMetadataKey("last_height"), &value);
    
    if (!s.ok() || value.size() != 8) {
        return std::nullopt;
    }

    return readLittleEndian<BlockHeight>(value.data());
}

auto LevelDbStorage::applyUtxoDiff(const std::vector<std::pair<TxOutPoint, UtxoEntry>>& added,
                                   const std::vector<TxOutPoint>& removed) -> VoidResult {
    if (!is_open_) return makeError(ErrorCode::kStorageWriteFailed, "Database not open");

    leveldb::WriteBatch batch;

    for (const auto& [outpoint, entry] : added) {
        ByteVec serialized_entry;
        entry.output.serialize(serialized_entry);
        
        char buf[8];
        writeLittleEndian(buf, entry.block_height);
        serialized_entry.insert(serialized_entry.end(), reinterpret_cast<std::byte*>(buf), reinterpret_cast<std::byte*>(buf) + sizeof(BlockHeight));
        serialized_entry.push_back(entry.is_coinbase ? std::byte{1} : std::byte{0});
        
        batch.Put(makeUtxoKey(outpoint), 
                  leveldb::Slice(reinterpret_cast<const char*>(serialized_entry.data()), serialized_entry.size()));
    }

    for (const auto& outpoint : removed) {
        batch.Delete(makeUtxoKey(outpoint));
    }

    leveldb::WriteOptions write_options;
    leveldb::Status s = db_->Write(write_options, &batch);
    if (!s.ok()) {
        return makeError(ErrorCode::kStorageWriteFailed, "Failed to apply UTXO diff: " + s.ToString());
    }

    return {};
}

auto LevelDbStorage::loadUtxoSet() -> Result<std::unordered_map<TxOutPoint, UtxoEntry, TxOutPointHash>> {
    if (!is_open_) return makeError(ErrorCode::kStorageWriteFailed, "Database not open");

    std::unordered_map<TxOutPoint, UtxoEntry, TxOutPointHash> utxo_set;
    
    leveldb::Iterator* it = db_->NewIterator(leveldb::ReadOptions());
    for (it->Seek("u"); it->Valid() && it->key().starts_with("u"); it->Next()) {
        auto key_span = it->key();
        if (key_span.size() != 1 + 32 + 4) continue; // 'u' + hash + index

        TxOutPoint outpoint;
        std::memcpy(outpoint.tx_hash.data(), key_span.data() + 1, 32);
        outpoint.output_index = readLittleEndian<std::uint32_t>(key_span.data() + 1 + 32);

        auto val_span = ByteSpan(reinterpret_cast<const std::byte*>(it->value().data()), it->value().size());
        auto res = TxOutput::deserialize(val_span);
        if (res) {
            auto& [output, bytes_read] = res.value();
            if (val_span.size() >= bytes_read + sizeof(BlockHeight) + 1) {
                BlockHeight height = readLittleEndian<BlockHeight>(val_span.data() + bytes_read);
                bool is_coinbase = val_span[bytes_read + sizeof(BlockHeight)] == std::byte{1};
                utxo_set[outpoint] = UtxoEntry{std::move(output), height, is_coinbase};
            }
        }
    }
    delete it;
    
    return utxo_set;
}

auto LevelDbStorage::storeMetadata(std::string_view key, ByteSpan value) -> VoidResult {
    if (!is_open_) return makeError(ErrorCode::kStorageWriteFailed, "Database not open");

    leveldb::WriteOptions write_options;
    leveldb::Status s = db_->Put(write_options, makeMetadataKey(key), 
                                 leveldb::Slice(reinterpret_cast<const char*>(value.data()), value.size()));
    if (!s.ok()) {
        return makeError(ErrorCode::kStorageWriteFailed, "Failed to store metadata: " + s.ToString());
    }
    
    return {};
}

auto LevelDbStorage::loadMetadata(std::string_view key) -> Result<ByteVec> {
    if (!is_open_) return makeError(ErrorCode::kStorageWriteFailed, "Database not open");

    std::string value;
    leveldb::Status s = db_->Get(leveldb::ReadOptions(), makeMetadataKey(key), &value);
    
    if (s.IsNotFound()) {
        return makeError(ErrorCode::kNotFound, "Metadata not found");
    } else if (!s.ok()) {
        return makeError(ErrorCode::kStorageWriteFailed, "Error reading metadata: " + s.ToString());
    }

    ByteVec bytes(value.size());
    std::memcpy(bytes.data(), value.data(), value.size());
    return bytes;
}

auto LevelDbStorage::flush() -> VoidResult {
    // LevelDB syncs automatically depending on options, but we can't easily force an explicit flush without closing
    return {};
}

auto LevelDbStorage::compact() -> VoidResult {
    if (is_open_) {
        db_->CompactRange(nullptr, nullptr);
    }
    return {};
}

} // namespace blockchain::storage
