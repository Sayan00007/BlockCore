// ==============================================================================
// BlockCore — Transaction Unit Tests
// ==============================================================================

#include "blockcore/core/Transaction.hpp"
#include "blockcore/core/Crypto.hpp"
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

/// Create a simple non-coinbase transaction for testing
auto makeTestTransaction() -> Transaction {
    TxInput input;
    // Reference a fake previous tx
    for (std::size_t i = 0; i < kHashSize; ++i) {
        input.prev_output.tx_hash[i] = static_cast<Byte>(i + 1);
    }
    input.prev_output.output_index = 0;
    input.signature_script = {Byte{0x48}, Byte{0x30}, Byte{0x45}};
    input.sequence = 0xFFFFFFFF;

    TxOutput output;
    output.value = 50'0000'0000;  // 50 coins
    output.pubkey_script = {Byte{0x76}, Byte{0xa9}, Byte{0x14}};

    std::vector<TxInput> inputs;
    inputs.push_back(std::move(input));

    std::vector<TxOutput> outputs;
    outputs.push_back(std::move(output));

    return Transaction(std::move(inputs), std::move(outputs), 1, 0);
}

/// Create a coinbase transaction for testing
auto makeTestCoinbase() -> Transaction {
    return createCoinbaseTx(0, kInitialBlockReward, {Byte{0x00}});
}

}  // namespace

// ==============================================================================
// TxInput Serialization
// ==============================================================================

TEST(TxInputTest, SerializeDeserializeRoundTrip) {
    TxInput original;
    for (std::size_t i = 0; i < kHashSize; ++i) {
        original.prev_output.tx_hash[i] = static_cast<Byte>(i);
    }
    original.prev_output.output_index = 42;
    original.signature_script = {Byte{0xAA}, Byte{0xBB}, Byte{0xCC}};
    original.sequence = 0xFFFFFFFE;

    ByteVec buf;
    original.serialize(buf);
    EXPECT_FALSE(buf.empty());

    auto result = TxInput::deserialize(ByteSpan{buf.data(), buf.size()});
    ASSERT_TRUE(result.has_value());

    auto& [parsed, bytes_consumed] = *result;
    EXPECT_EQ(bytes_consumed, buf.size());
    EXPECT_EQ(parsed.prev_output.tx_hash, original.prev_output.tx_hash);
    EXPECT_EQ(parsed.prev_output.output_index, original.prev_output.output_index);
    EXPECT_EQ(parsed.signature_script, original.signature_script);
    EXPECT_EQ(parsed.sequence, original.sequence);
}

TEST(TxInputTest, EstimatedSizeMatchesActual) {
    TxInput input;
    input.signature_script = {Byte{0x01}, Byte{0x02}, Byte{0x03}, Byte{0x04}};

    ByteVec buf;
    input.serialize(buf);
    EXPECT_EQ(input.estimatedSize(), buf.size());
}

// ==============================================================================
// TxOutput Serialization
// ==============================================================================

TEST(TxOutputTest, SerializeDeserializeRoundTrip) {
    TxOutput original;
    original.value = 12345'0000'0000;
    original.pubkey_script = {Byte{0x76}, Byte{0xa9}, Byte{0x14},
                              Byte{0xDE}, Byte{0xAD}};

    ByteVec buf;
    original.serialize(buf);
    EXPECT_FALSE(buf.empty());

    auto result = TxOutput::deserialize(ByteSpan{buf.data(), buf.size()});
    ASSERT_TRUE(result.has_value());

    auto& [parsed, bytes_consumed] = *result;
    EXPECT_EQ(bytes_consumed, buf.size());
    EXPECT_EQ(parsed.value, original.value);
    EXPECT_EQ(parsed.pubkey_script, original.pubkey_script);
}

TEST(TxOutputTest, EstimatedSizeMatchesActual) {
    TxOutput output;
    output.value = 100;
    output.pubkey_script = {Byte{0x00}, Byte{0x14}};

    ByteVec buf;
    output.serialize(buf);
    EXPECT_EQ(output.estimatedSize(), buf.size());
}

// ==============================================================================
// Transaction Serialization
// ==============================================================================

TEST(TransactionTest, SerializeDeserializeRoundTrip) {
    auto tx = makeTestTransaction();

    ByteVec buf;
    tx.serialize(buf);
    EXPECT_FALSE(buf.empty());

    auto result = Transaction::deserialize(ByteSpan{buf.data(), buf.size()});
    ASSERT_TRUE(result.has_value());

    auto& [parsed, bytes_consumed] = *result;
    EXPECT_EQ(bytes_consumed, buf.size());
    EXPECT_EQ(parsed.version(), tx.version());
    EXPECT_EQ(parsed.lockTime(), tx.lockTime());
    EXPECT_EQ(parsed.inputs().size(), tx.inputs().size());
    EXPECT_EQ(parsed.outputs().size(), tx.outputs().size());
    EXPECT_EQ(parsed.totalOutputValue(), tx.totalOutputValue());
}

TEST(TransactionTest, EstimatedSizeMatchesActual) {
    auto tx = makeTestTransaction();

    ByteVec buf;
    tx.serialize(buf);
    EXPECT_EQ(tx.estimatedSize(), buf.size());
}

// ==============================================================================
// Transaction Hash
// ==============================================================================

TEST(TransactionTest, HashIsLazyAndCached) {
    auto tx = makeTestTransaction();

    const auto& hash1 = tx.hash();
    const auto& hash2 = tx.hash();

    // Same hash on repeated calls
    EXPECT_EQ(hash1, hash2);
    // Hash is not null
    EXPECT_NE(hash1, kNullHash);
}

TEST(TransactionTest, DifferentTransactionsHaveDifferentHashes) {
    auto tx1 = makeTestTransaction();

    TxInput input;
    for (std::size_t i = 0; i < kHashSize; ++i) {
        input.prev_output.tx_hash[i] = static_cast<Byte>(kHashSize - i);
    }
    input.prev_output.output_index = 1;
    TxOutput output;
    output.value = 25'0000'0000;

    std::vector<TxInput> inputs;
    inputs.push_back(std::move(input));
    std::vector<TxOutput> outputs;
    outputs.push_back(std::move(output));

    Transaction tx2(std::move(inputs), std::move(outputs), 1, 0);

    EXPECT_NE(tx1.hash(), tx2.hash());
}

// ==============================================================================
// Coinbase Detection
// ==============================================================================

TEST(TransactionTest, IsCoinbaseDetection) {
    auto coinbase = makeTestCoinbase();
    EXPECT_TRUE(coinbase.isCoinbase());

    auto regular = makeTestTransaction();
    EXPECT_FALSE(regular.isCoinbase());
}

// ==============================================================================
// Total Output Value
// ==============================================================================

TEST(TransactionTest, TotalOutputValue) {
    TxInput input;
    input.prev_output.tx_hash[0] = Byte{0x01};

    TxOutput out1, out2;
    out1.value = 30'0000'0000;
    out2.value = 20'0000'0000;

    std::vector<TxInput> inputs;
    inputs.push_back(std::move(input));
    std::vector<TxOutput> outputs;
    outputs.push_back(std::move(out1));
    outputs.push_back(std::move(out2));

    Transaction tx(std::move(inputs), std::move(outputs));
    EXPECT_EQ(tx.totalOutputValue(), 50'0000'0000);
}

// ==============================================================================
// Structural Validation
// ==============================================================================

TEST(TransactionTest, ValidTransactionPasses) {
    auto tx = makeTestTransaction();
    auto result = tx.validateStructure();
    EXPECT_TRUE(result.has_value()) << result.error().message();
}

TEST(TransactionTest, ValidCoinbasePasses) {
    auto coinbase = makeTestCoinbase();
    auto result = coinbase.validateStructure();
    EXPECT_TRUE(result.has_value()) << result.error().message();
}

TEST(TransactionTest, EmptyInputsFails) {
    TxOutput output;
    output.value = 100;

    std::vector<TxInput> inputs;
    std::vector<TxOutput> outputs;
    outputs.push_back(std::move(output));

    Transaction tx(std::move(inputs), std::move(outputs));
    auto result = tx.validateStructure();
    EXPECT_FALSE(result.has_value());
    EXPECT_EQ(result.error().code(), ErrorCode::kInvalidTransaction);
}

TEST(TransactionTest, EmptyOutputsFails) {
    TxInput input;
    input.prev_output.tx_hash[0] = Byte{0x01};

    std::vector<TxInput> inputs;
    inputs.push_back(std::move(input));
    std::vector<TxOutput> outputs;

    Transaction tx(std::move(inputs), std::move(outputs));
    auto result = tx.validateStructure();
    EXPECT_FALSE(result.has_value());
    EXPECT_EQ(result.error().code(), ErrorCode::kInvalidTransaction);
}

TEST(TransactionTest, NegativeOutputValueFails) {
    TxInput input;
    input.prev_output.tx_hash[0] = Byte{0x01};

    TxOutput output;
    output.value = -1;

    std::vector<TxInput> inputs;
    inputs.push_back(std::move(input));
    std::vector<TxOutput> outputs;
    outputs.push_back(std::move(output));

    Transaction tx(std::move(inputs), std::move(outputs));
    auto result = tx.validateStructure();
    EXPECT_FALSE(result.has_value());
    EXPECT_EQ(result.error().code(), ErrorCode::kInvalidTxOutput);
}

// ==============================================================================
// Coinbase Factory
// ==============================================================================

TEST(CoinbaseFactoryTest, CreatesValidCoinbase) {
    ByteVec miner_script = {Byte{0x76}, Byte{0xa9}};
    auto tx = createCoinbaseTx(100, kInitialBlockReward, miner_script);

    EXPECT_TRUE(tx.isCoinbase());
    EXPECT_EQ(tx.outputs().size(), 1u);
    EXPECT_EQ(tx.outputs()[0].value, kInitialBlockReward);
    EXPECT_EQ(tx.outputs()[0].pubkey_script, miner_script);
}

TEST(CoinbaseFactoryTest, HeightEncodedInScript) {
    auto tx1 = createCoinbaseTx(0, kInitialBlockReward, {});
    auto tx2 = createCoinbaseTx(500, kInitialBlockReward, {});

    // Different heights should produce different scripts
    EXPECT_NE(tx1.inputs()[0].signature_script,
              tx2.inputs()[0].signature_script);
}

// ==============================================================================
// Clone
// ==============================================================================

TEST(TransactionTest, CloneProducesIdenticalHash) {
    auto original = makeTestTransaction();
    auto cloned = original.clone();

    EXPECT_EQ(original.hash(), cloned.hash());
    EXPECT_EQ(original.version(), cloned.version());
    EXPECT_EQ(original.lockTime(), cloned.lockTime());
    EXPECT_EQ(original.inputs().size(), cloned.inputs().size());
    EXPECT_EQ(original.outputs().size(), cloned.outputs().size());
}

// ==============================================================================
// Move Semantics (compile-time check)
// ==============================================================================

TEST(TransactionTest, MoveConstruction) {
    auto tx1 = makeTestTransaction();
    auto hash = tx1.hash();  // Compute hash before move

    Transaction tx2(std::move(tx1));
    EXPECT_EQ(tx2.hash(), hash);
}
