#include <gtest/gtest.h>
#include "blockcore/storage/LevelDbStorage.hpp"
#include "blockcore/core/Block.hpp"

#include <filesystem>

using namespace blockchain;
using namespace blockchain::core;
using namespace blockchain::storage;

class LevelDbStorageTest : public ::testing::Test {
protected:
    void SetUp() override {
        test_path = "test_leveldb_data";
        std::filesystem::remove_all(test_path);
        storage = std::make_shared<LevelDbStorage>();
    }

    void TearDown() override {
        storage->close();
        std::filesystem::remove_all(test_path);
    }

    std::string test_path;
    std::shared_ptr<LevelDbStorage> storage;
};

TEST_F(LevelDbStorageTest, OpenAndClose) {
    EXPECT_FALSE(storage->isOpen());
    
    auto res = storage->open(test_path);
    EXPECT_TRUE(res);
    EXPECT_TRUE(storage->isOpen());
    EXPECT_TRUE(std::filesystem::exists(test_path));

    storage->close();
    EXPECT_FALSE(storage->isOpen());
}

TEST_F(LevelDbStorageTest, StoreAndLoadBlock) {
    ASSERT_TRUE(storage->open(test_path));

    auto block = std::make_shared<Block>(createGenesisBlock());
    auto hash = block->hash();

    EXPECT_FALSE(storage->hasBlock(hash));

    auto res = storage->storeBlock(block, 0);
    EXPECT_TRUE(res);
    EXPECT_TRUE(storage->hasBlock(hash));

    auto load_res = storage->loadBlock(hash);
    ASSERT_TRUE(load_res);
    EXPECT_EQ(load_res.value()->hash(), hash);

    auto height_res = storage->loadBlockByHeight(0);
    ASSERT_TRUE(height_res);
    EXPECT_EQ(height_res.value()->hash(), hash);

    auto last_height = storage->lastBlockHeight();
    ASSERT_TRUE(last_height.has_value());
    EXPECT_EQ(last_height.value(), 0);
}

TEST_F(LevelDbStorageTest, StoreAndLoadMetadata) {
    ASSERT_TRUE(storage->open(test_path));

    std::string key = "test_key";
    std::string val_str = "hello leveldb";
    ByteSpan val_span(reinterpret_cast<const std::byte*>(val_str.data()), val_str.size());

    EXPECT_TRUE(storage->storeMetadata(key, val_span));

    auto load_res = storage->loadMetadata(key);
    ASSERT_TRUE(load_res);
    
    std::string loaded_str(reinterpret_cast<const char*>(load_res.value().data()), load_res.value().size());
    EXPECT_EQ(loaded_str, val_str);
}

TEST_F(LevelDbStorageTest, ApplyAndLoadUtxoDiff) {
    ASSERT_TRUE(storage->open(test_path));

    TxOutPoint outpoint{Hash256{}, 1};
    TxOutput output;
    output.value = 1000;
    UtxoEntry entry{output, 0, true};

    std::vector<std::pair<TxOutPoint, UtxoEntry>> added = {{outpoint, entry}};
    std::vector<TxOutPoint> removed;

    EXPECT_TRUE(storage->applyUtxoDiff(added, removed));

    auto load_res = storage->loadUtxoSet();
    ASSERT_TRUE(load_res);
    
    auto utxo_set = load_res.value();
    EXPECT_EQ(utxo_set.size(), 1);
    EXPECT_TRUE(utxo_set.contains(outpoint));
    EXPECT_EQ(utxo_set[outpoint].output.value, 1000);
}
