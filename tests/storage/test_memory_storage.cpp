#include <gtest/gtest.h>
#include "blockcore/storage/MemoryStorage.hpp"
#include "blockcore/core/Block.hpp"

using namespace blockchain::core;

class MemoryStorageTest : public ::testing::Test {
protected:
    void SetUp() override {
        storage = std::make_unique<MemoryStorage>();
        auto res = storage->open("test");
        ASSERT_TRUE(res.has_value());
    }

    std::unique_ptr<MemoryStorage> storage;
};

TEST_F(MemoryStorageTest, OpenAndClose) {
    EXPECT_TRUE(storage->isOpen());
    storage->close();
    EXPECT_FALSE(storage->isOpen());
}

TEST_F(MemoryStorageTest, StoreAndLoadBlock) {
    auto genesis = createGenesisBlock();
    auto hash = genesis.hash();
    auto shared = std::make_shared<const Block>(std::move(genesis));

    auto res = storage->storeBlock(shared, 0);
    ASSERT_TRUE(res.has_value());

    auto loaded = storage->loadBlock(hash);
    ASSERT_TRUE(loaded.has_value());
    EXPECT_EQ((*loaded)->hash(), hash);
}

TEST_F(MemoryStorageTest, LoadBlockByHeight) {
    auto genesis = createGenesisBlock();
    auto hash = genesis.hash();
    auto shared = std::make_shared<const Block>(std::move(genesis));

    auto res = storage->storeBlock(shared, 0);
    ASSERT_TRUE(res.has_value());

    auto loaded = storage->loadBlockByHeight(0);
    ASSERT_TRUE(loaded.has_value());
    EXPECT_EQ((*loaded)->hash(), hash);
}

TEST_F(MemoryStorageTest, HasBlock) {
    auto genesis = createGenesisBlock();
    auto hash = genesis.hash();
    auto shared = std::make_shared<const Block>(std::move(genesis));

    EXPECT_FALSE(storage->hasBlock(hash));

    auto res = storage->storeBlock(shared, 0);
    ASSERT_TRUE(res.has_value());

    EXPECT_TRUE(storage->hasBlock(hash));
}

TEST_F(MemoryStorageTest, LastBlockHeight) {
    EXPECT_FALSE(storage->lastBlockHeight().has_value());

    auto genesis = createGenesisBlock();
    auto shared = std::make_shared<const Block>(std::move(genesis));
    auto res = storage->storeBlock(shared, 0);
    ASSERT_TRUE(res.has_value());

    auto height = storage->lastBlockHeight();
    ASSERT_TRUE(height.has_value());
    EXPECT_EQ(*height, 0u);
}

TEST_F(MemoryStorageTest, MetadataCRUD) {
    blockchain::ByteVec value = {blockchain::Byte{0x01}, blockchain::Byte{0x02}};
    auto store_res = storage->storeMetadata("key1",
        blockchain::ByteSpan{value.data(), value.size()});
    ASSERT_TRUE(store_res.has_value());

    auto load_res = storage->loadMetadata("key1");
    ASSERT_TRUE(load_res.has_value());
    EXPECT_EQ(*load_res, value);

    // Non-existent key
    auto missing = storage->loadMetadata("missing");
    EXPECT_FALSE(missing.has_value());
}

TEST_F(MemoryStorageTest, FlushIsNoOp) {
    auto res = storage->flush();
    EXPECT_TRUE(res.has_value());
}

TEST_F(MemoryStorageTest, BlockNotFound) {
    blockchain::Hash256 dummy{};
    auto loaded = storage->loadBlock(dummy);
    EXPECT_FALSE(loaded.has_value());
}
