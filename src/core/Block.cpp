// ==============================================================================
// BlockCore — Block & BlockHeader Implementation
// ==============================================================================

#include "blockcore/core/Block.hpp"
#include "blockcore/core/Crypto.hpp"
#include "blockcore/core/MerkleTree.hpp"
#include "blockcore/core/Result.hpp"
#include "blockcore/core/Transaction.hpp"
#include "blockcore/core/Types.hpp"
#include "SerializationUtils.hpp"

#include <cstdint>
#include <cstring>
#include <memory>
#include <string>
#include "blockcore/core/NetworkParams.hpp"
#include <openssl/sha.h>
#include <chrono>
#include <utility>
#include <vector>

namespace blockchain::core {

using detail::writeLE;
using detail::readLE;
using detail::writeArray;
using detail::readArray;
using detail::writeCompactSize;
using detail::readCompactSize;
using detail::compactSizeLength;

// ==============================================================================
// BlockHeader Implementation
// ==============================================================================

auto BlockHeader::computeHash() const -> const Hash256& {
    if (!hash_computed) {
        ByteVec buf;
        buf.reserve(kSerializedSize);
        serialize(buf);
        block_hash = crypto::doubleSha256(ByteSpan{buf.data(), buf.size()});
        hash_computed = true;
    }
    return block_hash;
}

void BlockHeader::serialize(ByteVec& buffer) const {
    // Exactly 88 bytes:
    //   version           (4 bytes LE)
    //   prev_hash        (32 bytes)
    //   merkle_root      (32 bytes)
    //   timestamp         (8 bytes LE)
    //   difficulty_target (4 bytes LE)
    //   nonce             (8 bytes LE)

    buffer.reserve(buffer.size() + kSerializedSize);

    writeLE<BlockVersion>(buffer, version);
    writeArray(buffer, prev_hash);
    writeArray(buffer, merkle_root);
    writeLE<Timestamp>(buffer, timestamp);
    writeLE<DifficultyTarget>(buffer, difficulty_target);
    writeLE<Nonce>(buffer, nonce);
}

auto BlockHeader::deserialize(ByteSpan data) -> Result<std::pair<BlockHeader, std::size_t>> {
    if (data.size() < kSerializedSize) {
        return makeError(ErrorCode::kBufferTooSmall,
                         "BlockHeader needs " + std::to_string(kSerializedSize) +
                         " bytes, got " + std::to_string(data.size()));
    }

    std::size_t offset = 0;
    BlockHeader header;

    auto ver = readLE<BlockVersion>(data, offset);
    if (!ver) return std::unexpected(ver.error());
    header.version = *ver;

    auto prev = readArray<kHashSize>(data, offset);
    if (!prev) return std::unexpected(prev.error());
    header.prev_hash = *prev;

    auto merkle = readArray<kHashSize>(data, offset);
    if (!merkle) return std::unexpected(merkle.error());
    header.merkle_root = *merkle;

    auto ts = readLE<Timestamp>(data, offset);
    if (!ts) return std::unexpected(ts.error());
    header.timestamp = *ts;

    auto diff = readLE<DifficultyTarget>(data, offset);
    if (!diff) return std::unexpected(diff.error());
    header.difficulty_target = *diff;

    auto n = readLE<Nonce>(data, offset);
    if (!n) return std::unexpected(n.error());
    header.nonce = *n;

    // Hash is not serialized — computed lazily
    header.hash_computed = false;

    return std::make_pair(std::move(header), offset);
}

// ==============================================================================
// Block Implementation
// ==============================================================================

Block::Block(BlockHeader header, std::vector<Transaction> transactions)
    : header_(std::move(header))
    , transactions_(std::move(transactions))
{}

void Block::serialize(ByteVec& buffer) const {
    // Header (88 bytes)
    header_.serialize(buffer);

    // Transaction count (CompactSize)
    writeCompactSize(buffer, transactions_.size());

    // Each transaction
    for (const auto& tx : transactions_) {
        tx.serialize(buffer);
    }
}

auto Block::deserialize(ByteSpan data) -> Result<Block> {
    std::size_t offset = 0;

    // Deserialize header
    auto header_result = BlockHeader::deserialize(data);
    if (!header_result) return std::unexpected(header_result.error());
    offset += header_result->second;

    // Transaction count
    auto remaining = data.subspan(offset);
    std::size_t tx_offset = 0;
    auto tx_count = readCompactSize(remaining, tx_offset);
    if (!tx_count) return std::unexpected(tx_count.error());
    offset += tx_offset;

    // Deserialize each transaction
    std::vector<Transaction> transactions;
    transactions.reserve(static_cast<std::size_t>(*tx_count));

    for (std::uint64_t i = 0; i < *tx_count; ++i) {
        auto tx_remaining = data.subspan(offset);
        auto tx_result = Transaction::deserialize(tx_remaining);
        if (!tx_result) return std::unexpected(tx_result.error());
        offset += tx_result->second;
        transactions.push_back(std::move(tx_result->first));
    }

    return Block(std::move(header_result->first), std::move(transactions));
}

auto Block::validateStructure() const -> VoidResult {
    // Must have at least one transaction (the coinbase)
    if (transactions_.empty()) {
        return makeError(ErrorCode::kInvalidBlock, "Block has no transactions");
    }

    // First transaction must be a coinbase
    if (!transactions_[0].isCoinbase()) {
        return makeError(ErrorCode::kInvalidCoinbase,
                         "First transaction is not a coinbase");
    }

    // No other transaction may be a coinbase
    for (std::size_t i = 1; i < transactions_.size(); ++i) {
        if (transactions_[i].isCoinbase()) {
            return makeError(ErrorCode::kInvalidCoinbase,
                             "Multiple coinbase transactions at index " + std::to_string(i));
        }
    }

    // Validate each transaction's structure
    for (std::size_t i = 0; i < transactions_.size(); ++i) {
        auto result = transactions_[i].validateStructure();
        if (!result) {
            return makeError(result.error().code(),
                             "Transaction " + std::to_string(i) + ": " +
                             std::string(result.error().message()));
        }
    }

    // Merkle root must match
    Hash256 computed_root = computeMerkleRoot();
    if (computed_root != header_.merkle_root) {
        return makeError(ErrorCode::kInvalidMerkleRoot,
                         "Computed Merkle root does not match header");
    }

    // Block size check
    if (estimatedSize() > kMaxBlockSize) {
        return makeError(ErrorCode::kInvalidBlock,
                         "Block exceeds maximum size of " + std::to_string(kMaxBlockSize));
    }

    return {};
}

auto Block::computeMerkleRoot() const -> Hash256 {
    return core::computeMerkleRoot(std::span<const Transaction>{transactions_});
}

auto Block::estimatedSize() const noexcept -> std::size_t {
    std::size_t size = BlockHeader::kSerializedSize;
    size += compactSizeLength(transactions_.size());
    for (const auto& tx : transactions_) {
        size += tx.estimatedSize();
    }
    return size;
}

auto Block::clone() const -> Block {
    ByteVec buf;
    serialize(buf);
    auto result = deserialize(ByteSpan{buf.data(), buf.size()});
    return std::move(*result);
}

// ==============================================================================
// Genesis Block Factory
// ==============================================================================

auto createGenesisBlock() -> Block {
    const auto& params = NetworkParams::active();

    // ---- Coinbase Transaction ----

    // Vanity message in the coinbase script
    const std::string genesis_message = std::string(params.genesisMessage());
    ByteVec coinbase_script;
    // Push message length, then the message bytes
    coinbase_script.push_back(static_cast<Byte>(genesis_message.size()));
    for (char c : genesis_message) {
        coinbase_script.push_back(static_cast<Byte>(c));
    }

    TxInput coinbase_input;
    coinbase_input.prev_output.tx_hash = kNullHash;
    coinbase_input.prev_output.output_index = 0xFFFFFFFF;
    coinbase_input.signature_script = std::move(coinbase_script);
    coinbase_input.sequence = 0xFFFFFFFF;

    // Genesis output: reward to a null pubkey script (unspendable)
    TxOutput coinbase_output;
    coinbase_output.value = params.genesisReward();
    // Empty pubkey script (genesis reward is traditionally unspendable)
    coinbase_output.pubkey_script = {};

    std::vector<TxInput> inputs;
    inputs.push_back(std::move(coinbase_input));

    std::vector<TxOutput> outputs;
    outputs.push_back(std::move(coinbase_output));

    Transaction coinbase_tx(std::move(inputs), std::move(outputs), 1, 0);

    // ---- Block Header ----

    BlockHeader header;
    header.version = 1;
    header.prev_hash = kNullHash;  // No previous block
    header.timestamp = params.genesisTimestamp();
    header.difficulty_target = params.genesisTarget();
    header.nonce = params.genesisNonce();

    // Compute Merkle root from the single coinbase transaction
    std::vector<Transaction> transactions;
    transactions.push_back(std::move(coinbase_tx));

    header.merkle_root = core::computeMerkleRoot(
        std::span<const Transaction>{transactions});

    return Block(std::move(header), std::move(transactions));
}

}  // namespace blockchain::core
