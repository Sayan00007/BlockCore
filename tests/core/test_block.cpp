// ==============================================================================
// BlockCore — Block Unit Tests
// ==============================================================================

#include "blockcore/core/Block.hpp"
#include "blockcore/core/Crypto.hpp"
#include "blockcore/core/MerkleTree.hpp"
#include "blockcore/core/Transaction.hpp"
#include "blockcore/core/Types.hpp"

#include <gtest/gtest.h>

#include <cstdint>
#include <utility>
#include <vector>

using namespace blockchain;
using namespace blockchain::core;

// ==============================================================================
// Helpers
// ==============================================================================

namespace {

/// Create a valid block with a single coinbase transaction
auto makeValidBlock(BlockHeight height = 0, const Hash256& prev_hash = kNullHash) -> Block {
    auto coinbase = createCoinbaseTx(height, kInitialBlockReward, {Byte{0x00}});

    BlockHeader header;
    header.version = 1;
    header.prev_hash = prev_hash;
    header.timestamp = 1724000000 + height * 600;
    header.difficulty_target = 0x1f00ffff;
    header.nonce = 0;

    std::vector<Transaction> txs;
    txs.push_back(std::move(coinbase));

    // Compute Merkle root
    header.merkle_root = computeMerkleRoot(std::span<const Transaction>{txs});

    return Block(std::move(header), std::move(txs));
}

}  // namespace

// ==============================================================================
// BlockHeader Serialization
// ==============================================================================

TEST(BlockHeaderTest, SerializeProducesExactly88Bytes) {
    BlockHeader header;
    header.version = 1;
    header.prev_hash = kNullHash;
    header.merkle_root = kNullHash;
    header.timestamp = 1724000000;
    header.difficulty_target = 0x1f00ffff;
    header.nonce = 42;

    ByteVec buf;
    header.serialize(buf);
    EXPECT_EQ(buf.size(), BlockHeader::kSerializedSize);
    EXPECT_EQ(buf.size(), 88u);
}

TEST(BlockHeaderTest, SerializeDeserializeRoundTrip) {
    BlockHeader original;
    original.version = 2;
    for (std::size_t i = 0; i < kHashSize; ++i) {
        original.prev_hash[i] = static_cast<Byte>(i);
        original.merkle_root[i] = static_cast<Byte>(kHashSize - i);
    }
    original.timestamp = 1700000000;
    original.difficulty_target = 0x1d00ffff;
    original.nonce = 123456789;

    ByteVec buf;
    original.serialize(buf);

    auto result = BlockHeader::deserialize(ByteSpan{buf.data(), buf.size()});
    ASSERT_TRUE(result.has_value());

    auto& [parsed, bytes_consumed] = *result;
    EXPECT_EQ(bytes_consumed, 88u);
    EXPECT_EQ(parsed.version, original.version);
    EXPECT_EQ(parsed.prev_hash, original.prev_hash);
    EXPECT_EQ(parsed.merkle_root, original.merkle_root);
    EXPECT_EQ(parsed.timestamp, original.timestamp);
    EXPECT_EQ(parsed.difficulty_target, original.difficulty_target);
    EXPECT_EQ(parsed.nonce, original.nonce);
}

TEST(BlockHeaderTest, DeserializeFailsOnTooFewBytes) {
    ByteVec short_buf(50, Byte{0x00});
    auto result = BlockHeader::deserialize(ByteSpan{short_buf.data(), short_buf.size()});
    EXPECT_FALSE(result.has_value());
    EXPECT_EQ(result.error().code(), ErrorCode::kBufferTooSmall);
}

// ==============================================================================
// BlockHeader Hash
// ==============================================================================

TEST(BlockHeaderTest, ComputeHashIsCached) {
    BlockHeader header;
    header.version = 1;
    header.timestamp = 1724000000;
    header.difficulty_target = 0x1f00ffff;
    header.nonce = 0;

    const auto& hash1 = header.computeHash();
    const auto& hash2 = header.computeHash();

    EXPECT_EQ(hash1, hash2);
    EXPECT_NE(hash1, kNullHash);
}

TEST(BlockHeaderTest, HashInvalidatesOnNonceChange) {
    BlockHeader header;
    header.version = 1;
    header.timestamp = 1724000000;
    header.difficulty_target = 0x1f00ffff;
    header.nonce = 0;

    auto hash_before = header.computeHash();

    header.nonce = 1;
    header.hash_computed = false;  // Manual invalidation

    auto hash_after = header.computeHash();

    EXPECT_NE(hash_before, hash_after) << "Hash should change when nonce changes";
}

// ==============================================================================
// Block Serialization
// ==============================================================================

TEST(BlockTest, SerializeDeserializeRoundTrip) {
    auto block = makeValidBlock();

    ByteVec buf;
    block.serialize(buf);
    EXPECT_FALSE(buf.empty());

    auto result = Block::deserialize(ByteSpan{buf.data(), buf.size()});
    ASSERT_TRUE(result.has_value());

    auto& parsed = *result;
    EXPECT_EQ(parsed.version(), block.version());
    EXPECT_EQ(parsed.prevHash(), block.prevHash());
    EXPECT_EQ(parsed.timestamp(), block.timestamp());
    EXPECT_EQ(parsed.difficultyTarget(), block.difficultyTarget());
    EXPECT_EQ(parsed.nonce(), block.nonce());
    EXPECT_EQ(parsed.transactionCount(), block.transactionCount());
}

TEST(BlockTest, EstimatedSizeMatchesActual) {
    auto block = makeValidBlock();

    ByteVec buf;
    block.serialize(buf);
    EXPECT_EQ(block.estimatedSize(), buf.size());
}

// ==============================================================================
// Block Validation
// ==============================================================================

TEST(BlockTest, ValidBlockPassesStructuralValidation) {
    auto block = makeValidBlock();
    auto result = block.validateStructure();
    EXPECT_TRUE(result.has_value()) << result.error().message();
}

TEST(BlockTest, EmptyTransactionsFails) {
    BlockHeader header;
    header.version = 1;
    std::vector<Transaction> empty_txs;

    Block block(std::move(header), std::move(empty_txs));
    auto result = block.validateStructure();
    EXPECT_FALSE(result.has_value());
    EXPECT_EQ(result.error().code(), ErrorCode::kInvalidBlock);
}

TEST(BlockTest, MissingCoinbaseFails) {
    // Create a block where the first tx is NOT a coinbase
    TxInput input;
    input.prev_output.tx_hash[0] = Byte{0x01};  // Non-null hash
    input.prev_output.output_index = 0;
    input.signature_script = {Byte{0x01}, Byte{0x02}};

    TxOutput output;
    output.value = 100;

    std::vector<TxInput> inputs;
    inputs.push_back(std::move(input));
    std::vector<TxOutput> outputs;
    outputs.push_back(std::move(output));

    Transaction non_coinbase(std::move(inputs), std::move(outputs));

    BlockHeader header;
    header.version = 1;
    std::vector<Transaction> txs;
    txs.push_back(std::move(non_coinbase));

    // Set merkle root
    header.merkle_root = computeMerkleRoot(std::span<const Transaction>{txs});

    Block block(std::move(header), std::move(txs));
    auto result = block.validateStructure();
    EXPECT_FALSE(result.has_value());
    EXPECT_EQ(result.error().code(), ErrorCode::kInvalidCoinbase);
}

TEST(BlockTest, WrongMerkleRootFails) {
    auto block = makeValidBlock();

    // Corrupt the merkle root
    auto& header = const_cast<Block&>(block).mutableHeader();
    header.merkle_root[0] = Byte{0xFF};

    auto result = block.validateStructure();
    EXPECT_FALSE(result.has_value());
    EXPECT_EQ(result.error().code(), ErrorCode::kInvalidMerkleRoot);
}

// ==============================================================================
// Block Merkle Root
// ==============================================================================

TEST(BlockTest, ComputeMerkleRootMatchesStandalone) {
    auto block = makeValidBlock();

    auto block_root = block.computeMerkleRoot();
    auto standalone_root = computeMerkleRoot(block.transactions());

    EXPECT_EQ(block_root, standalone_root);
}

// ==============================================================================
// Block Nonce Mutation
// ==============================================================================

TEST(BlockTest, SetNonceInvalidatesHash) {
    auto block = makeValidBlock();

    auto hash1 = block.hash();
    block.setNonce(999);
    auto hash2 = block.hash();

    EXPECT_NE(hash1, hash2);
}

TEST(BlockTest, SetTimestampInvalidatesHash) {
    auto block = makeValidBlock();

    auto hash1 = block.hash();
    block.setTimestamp(1724099999);
    auto hash2 = block.hash();

    EXPECT_NE(hash1, hash2);
}

// ==============================================================================
// Genesis Block
// ==============================================================================

TEST(GenesisTest, GenesisBlockIsDeterministic) {
    auto genesis1 = createGenesisBlock();
    auto genesis2 = createGenesisBlock();

    EXPECT_EQ(genesis1.hash(), genesis2.hash());
}

TEST(GenesisTest, GenesisBlockPassesValidation) {
    auto genesis = createGenesisBlock();
    auto result = genesis.validateStructure();
    EXPECT_TRUE(result.has_value()) << result.error().message();
}

TEST(GenesisTest, GenesisHasSingleCoinbaseTransaction) {
    auto genesis = createGenesisBlock();
    EXPECT_EQ(genesis.transactionCount(), 1u);
    EXPECT_TRUE(genesis.transactions()[0].isCoinbase());
}

TEST(GenesisTest, GenesisPrevHashIsNull) {
    auto genesis = createGenesisBlock();
    EXPECT_EQ(genesis.prevHash(), kNullHash);
}

TEST(GenesisTest, GenesisHasCorrectReward) {
    auto genesis = createGenesisBlock();
    EXPECT_EQ(genesis.transactions()[0].totalOutputValue(), kInitialBlockReward);
}

// ==============================================================================
// Block Clone
// ==============================================================================

TEST(BlockTest, CloneProducesIdenticalHash) {
    auto original = makeValidBlock();
    auto hash_before = original.hash();

    auto cloned = original.clone();
    EXPECT_EQ(cloned.hash(), hash_before);
    EXPECT_EQ(cloned.transactionCount(), original.transactionCount());
}
