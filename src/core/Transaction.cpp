// ==============================================================================
// BlockCore — Transaction Implementation (UTXO Model)
// ==============================================================================

#include "blockcore/core/Transaction.hpp"
#include "blockcore/core/Crypto.hpp"
#include "blockcore/core/Result.hpp"
#include "blockcore/core/Types.hpp"
#include "SerializationUtils.hpp"

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <numeric>
#include <utility>
#include <vector>

namespace blockchain::core {

using detail::writeLE;
using detail::readLE;
using detail::writeBytes;
using detail::writeArray;
using detail::readArray;
using detail::readBytes;
using detail::writeCompactSize;
using detail::readCompactSize;
using detail::compactSizeLength;

// ==============================================================================
// TxOutPointHash
// ==============================================================================

auto TxOutPointHash::operator()(const TxOutPoint& point) const noexcept -> std::size_t {
    // Use first 8 bytes of tx_hash XOR'd with output_index for distribution
    std::size_t hash_part = 0;
    std::memcpy(&hash_part, point.tx_hash.data(), sizeof(hash_part));
    return hash_part ^ static_cast<std::size_t>(point.output_index);
}

// ==============================================================================
// TxInput Serialization
// ==============================================================================

void TxInput::serialize(ByteVec& buffer, std::uint32_t tx_version) const {
    if (tx_version >= 3) {
        // v3+: RingCT inputs
        writeCompactSize(buffer, ring_outputs.size());
        for (const auto& ring_out : ring_outputs) {
            writeArray(buffer, ring_out.tx_hash);
            writeLE<std::uint32_t>(buffer, ring_out.output_index);
        }
        
        if (key_image) {
            buffer.push_back(std::byte{1});
            writeArray(buffer, *key_image);
        } else {
            buffer.push_back(std::byte{0});
        }
    } else {
        // v1/v2: Transparent prev_output
        writeArray(buffer, prev_output.tx_hash);
        writeLE<std::uint32_t>(buffer, prev_output.output_index);
    }

    // signature_script: CompactSize length + raw bytes
    writeCompactSize(buffer, signature_script.size());
    writeBytes(buffer, ByteSpan{signature_script.data(), signature_script.size()});

    // sequence (4 bytes LE)
    writeLE<std::uint32_t>(buffer, sequence);

    // WASM redeemer (v2+)
    if (tx_version >= 2) {
        if (redeemer) {
            writeCompactSize(buffer, redeemer->size());
            writeBytes(buffer, ByteSpan{redeemer->data(), redeemer->size()});
        } else {
            writeCompactSize(buffer, 0); // null redeemer
        }
    }
}

auto TxInput::deserialize(ByteSpan data, std::uint32_t tx_version) -> Result<std::pair<TxInput, std::size_t>> {
    std::size_t offset = 0;
    TxInput input;

    if (tx_version >= 3) {
        // v3+: RingCT inputs
        auto num_ring = readCompactSize(data, offset);
        if (!num_ring) return std::unexpected(num_ring.error());
        
        for (std::size_t i = 0; i < *num_ring; ++i) {
            TxOutPoint ring_out;
            auto tx_hash = readArray<kHashSize>(data, offset);
            if (!tx_hash) return std::unexpected(tx_hash.error());
            ring_out.tx_hash = *tx_hash;
            
            auto out_idx = readLE<std::uint32_t>(data, offset);
            if (!out_idx) return std::unexpected(out_idx.error());
            ring_out.output_index = *out_idx;
            
            input.ring_outputs.push_back(ring_out);
        }
        
        auto has_ki = readBytes(data, 1, offset);
        if (!has_ki) return std::unexpected(has_ki.error());
        
        if (has_ki.value()[0] != std::byte{0}) {
            auto ki = readArray<32>(data, offset);
            if (!ki) return std::unexpected(ki.error());
            input.key_image = *ki;
        }
    } else {
        // prev_output: tx_hash (32 bytes)
        auto tx_hash = readArray<kHashSize>(data, offset);
        if (!tx_hash) return std::unexpected(tx_hash.error());
        input.prev_output.tx_hash = *tx_hash;

        // prev_output: output_index (4 bytes LE)
        auto out_idx = readLE<std::uint32_t>(data, offset);
        if (!out_idx) return std::unexpected(out_idx.error());
        input.prev_output.output_index = *out_idx;
    }

    // signature_script: CompactSize length + raw bytes
    auto script_len = readCompactSize(data, offset);
    if (!script_len) return std::unexpected(script_len.error());

    auto script = readBytes(data, static_cast<std::size_t>(*script_len), offset);
    if (!script) return std::unexpected(script.error());
    input.signature_script = std::move(*script);

    // sequence (4 bytes LE)
    auto seq = readLE<std::uint32_t>(data, offset);
    if (!seq) return std::unexpected(seq.error());
    input.sequence = *seq;

    // WASM redeemer (v2+)
    if (tx_version >= 2) {
        auto redeemer_len = readCompactSize(data, offset);
        if (!redeemer_len) return std::unexpected(redeemer_len.error());
        if (*redeemer_len > 0) {
            auto red = readBytes(data, static_cast<std::size_t>(*redeemer_len), offset);
            if (!red) return std::unexpected(red.error());
            input.redeemer = std::move(*red);
        }
    }

    return std::make_pair(std::move(input), offset);
}

auto TxInput::estimatedSize(std::uint32_t tx_version) const noexcept -> std::size_t {
    std::size_t sz = 0;
    if (tx_version >= 3) {
        sz += compactSizeLength(ring_outputs.size());
        sz += ring_outputs.size() * (kHashSize + sizeof(std::uint32_t));
        sz += 1; // has_key_image byte
        if (key_image) sz += 32;
    } else {
        sz += kHashSize + sizeof(std::uint32_t); // prev_output
    }
    
    sz += compactSizeLength(signature_script.size())
        + signature_script.size()
        + sizeof(std::uint32_t);               // sequence
                   
    if (tx_version >= 2) {
        if (redeemer) {
            sz += compactSizeLength(redeemer->size()) + redeemer->size();
        } else {
            sz += compactSizeLength(0);
        }
    }
    return sz;
}

// ==============================================================================
// TxOutput Serialization
// ==============================================================================

void TxOutput::serialize(ByteVec& buffer, std::uint32_t tx_version) const {
    if (tx_version >= 3) {
        // v3+: Confidential amount (Pedersen Commitment) + range proof
        if (commitment) {
            buffer.push_back(std::byte{1});
            writeArray(buffer, *commitment);
        } else {
            buffer.push_back(std::byte{0});
        }
        
        if (range_proof) {
            writeCompactSize(buffer, range_proof->size());
            writeBytes(buffer, ByteSpan{range_proof->data(), range_proof->size()});
        } else {
            writeCompactSize(buffer, 0);
        }
    } else {
        // value (8 bytes LE)
        writeLE<std::int64_t>(buffer, value);
    }

    // pubkey_script: CompactSize length + raw bytes
    writeCompactSize(buffer, pubkey_script.size());
    writeBytes(buffer, ByteSpan{pubkey_script.data(), pubkey_script.size()});

    // WASM datum (v2+)
    if (tx_version >= 2) {
        if (datum) {
            writeCompactSize(buffer, datum->size());
            writeBytes(buffer, ByteSpan{datum->data(), datum->size()});
        } else {
            writeCompactSize(buffer, 0); // null datum
        }
    }
}

auto TxOutput::deserialize(ByteSpan data, std::uint32_t tx_version) -> Result<std::pair<TxOutput, std::size_t>> {
    std::size_t offset = 0;
    TxOutput output;

    if (tx_version >= 3) {
        // v3+: Confidential amount (Pedersen Commitment) + range proof
        auto has_comm = readBytes(data, 1, offset);
        if (!has_comm) return std::unexpected(has_comm.error());
        
        if (has_comm.value()[0] != std::byte{0}) {
            auto comm = readArray<33>(data, offset);
            if (!comm) return std::unexpected(comm.error());
            output.commitment = *comm;
        }
        
        auto proof_len = readCompactSize(data, offset);
        if (!proof_len) return std::unexpected(proof_len.error());
        if (*proof_len > 0) {
            auto proof = readBytes(data, static_cast<std::size_t>(*proof_len), offset);
            if (!proof) return std::unexpected(proof.error());
            output.range_proof = std::move(*proof);
        }
    } else {
        // value (8 bytes LE)
        auto val = readLE<std::int64_t>(data, offset);
        if (!val) return std::unexpected(val.error());
        output.value = *val;
    }

    // pubkey_script: CompactSize length + raw bytes
    auto script_len = readCompactSize(data, offset);
    if (!script_len) return std::unexpected(script_len.error());

    auto script = readBytes(data, static_cast<std::size_t>(*script_len), offset);
    if (!script) return std::unexpected(script.error());
    output.pubkey_script = std::move(*script);

    // WASM datum (v2+)
    if (tx_version >= 2) {
        auto datum_len = readCompactSize(data, offset);
        if (!datum_len) return std::unexpected(datum_len.error());
        if (*datum_len > 0) {
            auto dat = readBytes(data, static_cast<std::size_t>(*datum_len), offset);
            if (!dat) return std::unexpected(dat.error());
            output.datum = std::move(*dat);
        }
    }

    return std::make_pair(std::move(output), offset);
}

auto TxOutput::estimatedSize(std::uint32_t tx_version) const noexcept -> std::size_t {
    std::size_t sz = 0;
    if (tx_version >= 3) {
        sz += 1; // has_commitment byte
        if (commitment) sz += 33;
        
        if (range_proof) {
            sz += compactSizeLength(range_proof->size()) + range_proof->size();
        } else {
            sz += compactSizeLength(0);
        }
    } else {
        sz += sizeof(Amount); // value
    }
    
    sz += compactSizeLength(pubkey_script.size())
        + pubkey_script.size();
                   
    if (tx_version >= 2) {
        if (datum) {
            sz += compactSizeLength(datum->size()) + datum->size();
        } else {
            sz += compactSizeLength(0);
        }
    }
    return sz;
}

// ==============================================================================
// Transaction
// ==============================================================================

Transaction::Transaction(std::vector<TxInput> inputs,
                         std::vector<TxOutput> outputs,
                         std::uint32_t version,
                         Timestamp lock_time)
    : version_(version)
    , lock_time_(lock_time)
    , inputs_(std::move(inputs))
    , outputs_(std::move(outputs))
    , cached_hash_{}
    , hash_computed_(false)
{}

auto Transaction::hash() const -> const Hash256& {
    if (!hash_computed_) {
        ByteVec buf;
        serialize(buf);
        cached_hash_ = crypto::doubleSha256(ByteSpan{buf.data(), buf.size()});
        hash_computed_ = true;
    }
    return cached_hash_;
}

auto Transaction::isCoinbase() const noexcept -> bool {
    if (inputs_.size() != 1) return false;
    const auto& prev = inputs_[0].prev_output;
    return prev.tx_hash == kNullHash && prev.output_index == 0xFFFFFFFF;
}

auto Transaction::totalOutputValue() const noexcept -> Amount {
    Amount total = 0;
    for (const auto& output : outputs_) {
        total += output.value;
    }
    return total;
}

auto Transaction::estimatedSize() const noexcept -> std::size_t {
    std::size_t size = sizeof(std::uint32_t);  // version

    size += compactSizeLength(inputs_.size());
    for (const auto& input : inputs_) {
        size += input.estimatedSize(version_);
    }

    size += compactSizeLength(outputs_.size());
    for (const auto& output : outputs_) {
        size += output.estimatedSize(version_);
    }

    size += sizeof(Timestamp);  // lock_time
    return size;
}

void Transaction::serialize(ByteVec& buffer) const {
    // version (4 bytes LE)
    writeLE<std::uint32_t>(buffer, version_);

    // inputs: CompactSize count + each input
    writeCompactSize(buffer, inputs_.size());
    for (const auto& input : inputs_) {
        input.serialize(buffer, version_);
    }

    // outputs: CompactSize count + each output
    writeCompactSize(buffer, outputs_.size());
    for (const auto& output : outputs_) {
        output.serialize(buffer, version_);
    }

    // lock_time (8 bytes LE)
    writeLE<Timestamp>(buffer, lock_time_);
}

auto Transaction::deserialize(ByteSpan data) -> Result<std::pair<Transaction, std::size_t>> {
    std::size_t offset = 0;

    // version (4 bytes LE)
    auto ver = readLE<std::uint32_t>(data, offset);
    if (!ver) return std::unexpected(ver.error());

    // inputs
    auto input_count = readCompactSize(data, offset);
    if (!input_count) return std::unexpected(input_count.error());

    std::vector<TxInput> inputs;
    inputs.reserve(static_cast<std::size_t>(*input_count));
    for (std::uint64_t i = 0; i < *input_count; ++i) {
        auto remaining = data.subspan(offset);
        auto input_result = TxInput::deserialize(remaining, *ver);
        if (!input_result) return std::unexpected(input_result.error());
        offset += input_result->second;
        inputs.push_back(std::move(input_result->first));
    }

    // outputs
    auto output_count = readCompactSize(data, offset);
    if (!output_count) return std::unexpected(output_count.error());

    std::vector<TxOutput> outputs;
    outputs.reserve(static_cast<std::size_t>(*output_count));
    for (std::uint64_t i = 0; i < *output_count; ++i) {
        auto remaining = data.subspan(offset);
        auto output_result = TxOutput::deserialize(remaining, *ver);
        if (!output_result) return std::unexpected(output_result.error());
        offset += output_result->second;
        outputs.push_back(std::move(output_result->first));
    }

    // lock_time (8 bytes LE)
    auto lt = readLE<Timestamp>(data, offset);
    if (!lt) return std::unexpected(lt.error());

    Transaction tx(std::move(inputs), std::move(outputs), *ver, *lt);
    return std::make_pair(std::move(tx), offset);
}

auto Transaction::validateStructure() const -> VoidResult {
    // Must have at least one input
    if (inputs_.empty()) {
        return makeError(ErrorCode::kInvalidTransaction, "Transaction has no inputs");
    }

    // Must have at least one output
    if (outputs_.empty()) {
        return makeError(ErrorCode::kInvalidTransaction, "Transaction has no outputs");
    }

    // All output values must be non-negative
    for (std::size_t i = 0; i < outputs_.size(); ++i) {
        if (outputs_[i].value < 0) {
            return makeError(ErrorCode::kInvalidTxOutput,
                             "Output " + std::to_string(i) + " has negative value");
        }
    }

    // Total output value must not exceed max money supply
    // (21 million coins × 10^8 satoshis)
    constexpr Amount kMaxMoney = 21'000'000LL * 100'000'000LL;
    Amount total = totalOutputValue();
    if (total > kMaxMoney) {
        return makeError(ErrorCode::kInvalidTxOutput,
                         "Total output value exceeds max money supply");
    }

    // Transaction size must be within block limits
    if (estimatedSize() > kMaxBlockSize) {
        return makeError(ErrorCode::kTxTooLarge, "Transaction exceeds max block size");
    }

    // Coinbase-specific checks
    if (isCoinbase()) {
        // Coinbase must have exactly one input
        // (Already guaranteed by isCoinbase(), but let's be explicit)
        if (inputs_.size() != 1) {
            return makeError(ErrorCode::kInvalidCoinbase,
                             "Coinbase must have exactly one input");
        }
        // Coinbase script size: 2 to 100 bytes (Bitcoin consensus rule)
        auto script_size = inputs_[0].signature_script.size();
        if (script_size < 2 || script_size > 100) {
            return makeError(ErrorCode::kInvalidCoinbase,
                             "Coinbase script size must be 2-100 bytes");
        }
    } else {
        // Non-coinbase: no input should reference a null outpoint
        for (const auto& input : inputs_) {
            if (input.prev_output.tx_hash == kNullHash) {
                return makeError(ErrorCode::kInvalidTxInput,
                                 "Non-coinbase input references null tx hash");
            }
        }
    }

    return {};
}

auto Transaction::clone() const -> Transaction {
    // Deep copy via serialize → deserialize round-trip
    ByteVec buf;
    serialize(buf);
    auto result = deserialize(ByteSpan{buf.data(), buf.size()});
    // Clone should always succeed for a valid transaction
    return std::move(result->first);
}

void Transaction::invalidateHash() noexcept {
    hash_computed_ = false;
}

// ==============================================================================
// Coinbase Transaction Factory
// ==============================================================================

auto createCoinbaseTx(BlockHeight height,
                      Amount reward,
                      const ByteVec& miner_pubkey_script) -> Transaction {
    // Coinbase input: null outpoint with height encoded in the script
    TxInput coinbase_input;
    coinbase_input.prev_output.tx_hash = kNullHash;
    coinbase_input.prev_output.output_index = 0xFFFFFFFF;

    // Encode height in the signature script (BIP34 style)
    // Format: [push_size] [height_bytes_LE] [optional_extra_nonce]
    ByteVec script;
    if (height < 17) {
        // OP_0 through OP_16 for tiny heights
        script.push_back(static_cast<Byte>(height + 0x50 + 1));  // OP_1 = 0x51, etc.
    } else {
        // Push height as little-endian integer
        ByteVec height_bytes;
        auto h = height;
        while (h > 0) {
            height_bytes.push_back(static_cast<Byte>(h & 0xFF));
            h >>= 8;
        }
        script.push_back(static_cast<Byte>(height_bytes.size()));
        script.insert(script.end(), height_bytes.begin(), height_bytes.end());
    }

    // Pad to minimum coinbase script size (2 bytes)
    while (script.size() < 2) {
        script.push_back(Byte{0x00});
    }

    coinbase_input.signature_script = std::move(script);
    coinbase_input.sequence = 0xFFFFFFFF;

    // Single output with the reward
    TxOutput coinbase_output;
    coinbase_output.value = reward;
    coinbase_output.pubkey_script = miner_pubkey_script;

    std::vector<TxInput> inputs;
    inputs.push_back(std::move(coinbase_input));

    std::vector<TxOutput> outputs;
    outputs.push_back(std::move(coinbase_output));

    return Transaction(std::move(inputs), std::move(outputs), 1, 0);
}

}  // namespace blockchain::core
