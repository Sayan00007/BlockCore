#include <gtest/gtest.h>
#include "blockcore/wallet/WalletManager.hpp"
#include "blockcore/wallet/Wallet.hpp"
#include "blockcore/core/Chain.hpp"
#include "blockcore/core/Crypto.hpp"
#include "blockcore/core/Mempool.hpp"
#include "blockcore/mining/Miner.hpp"
#include "blockcore/storage/MemoryStorage.hpp"
#include <memory>
#include <filesystem>
#include <thread>
#include <mutex>
#include <vector>

using namespace blockchain;
using namespace blockchain::wallet;
using namespace blockchain::core;

class WalletManagerTest : public ::testing::Test {
protected:
    void SetUp() override {
        storage = std::make_shared<MemoryStorage>();
        ASSERT_TRUE(storage->open("").has_value());
        
        chain = std::make_shared<Chain>();
        ASSERT_TRUE(chain->initialize(storage).has_value());

        wallet = std::make_shared<Wallet>();
        wallet_manager = std::make_unique<WalletManager>(wallet, *chain);
    }

    std::shared_ptr<MemoryStorage> storage;
    std::shared_ptr<Chain> chain;
    std::shared_ptr<Wallet> wallet;
    std::unique_ptr<WalletManager> wallet_manager;
};

TEST_F(WalletManagerTest, InitialBalanceIsZero) {
    EXPECT_EQ(wallet_manager->getBalance(), 0);
}

TEST_F(WalletManagerTest, CreateTransactionInsufficientFunds) {
    Wallet temp_wallet;
    ASSERT_TRUE(temp_wallet.initializeNew().has_value());
    auto addr_res = temp_wallet.generateNewAddress();
    ASSERT_TRUE(addr_res.has_value());

    auto tx_res = wallet_manager->createTransaction(addr_res.value(), 1000, 10);
    ASSERT_FALSE(tx_res.has_value());
    EXPECT_EQ(tx_res.error().code(), ErrorCode::kInsufficientFunds);
}

TEST_F(WalletManagerTest, BalanceSyncsDynamicallyWithExistingChainUtxos) {
    ASSERT_TRUE(wallet->initializeNew().has_value());
    auto addr_res = wallet->generateNewAddress();
    ASSERT_TRUE(addr_res.has_value());

    // Build and add a block paying the wallet address directly onto chain
    auto tip = chain->tip();
    BlockHeader header;
    header.prev_hash = tip->hash();
    header.difficulty_target = chain->currentDifficulty();
    header.timestamp = tip->timestamp() + kTargetSpacing;

    const auto& pkh = addr_res.value().getHash();
    ByteVec p2pkh_script{std::byte{0x76}, std::byte{0xA9}, std::byte{0x14}};
    p2pkh_script.insert(p2pkh_script.end(), pkh.begin(), pkh.end());
    p2pkh_script.push_back(std::byte{0x88});
    p2pkh_script.push_back(std::byte{0xAC});

    Transaction coinbase = createCoinbaseTx(chain->height() + 1, Chain::blockReward(1), p2pkh_script);
    std::vector<Transaction> txs;
    txs.push_back(std::move(coinbase));
    auto block = std::make_unique<Block>(std::move(header), std::move(txs));
    block->mutableHeader().merkle_root = block->computeMerkleRoot();
    while (!crypto::meetsDifficulty(block->hash(), block->difficultyTarget())) {
        block->setNonce(block->nonce() + 1);
    }
    ASSERT_TRUE(chain->addBlock(std::move(block)).has_value());

    // Simulate a freshly constructed WalletManager (e.g. after restart / P2P sync / mnemonic restore)
    WalletManager fresh_manager(wallet, *chain);
    EXPECT_EQ(fresh_manager.getBalance(), Chain::blockReward(1));

    // Verify funds synced from Chain are also spendable via createTransaction AND accepted by Mempool
    auto recipient = wallet->generateNewAddress();
    ASSERT_TRUE(recipient.has_value());
    auto spend_tx = fresh_manager.createTransaction(recipient.value(), 50000000, 1000);
    ASSERT_TRUE(spend_tx.has_value());

    Mempool mempool(*chain);
    auto mempool_res = mempool.addTransaction(std::move(*spend_tx.value()));
    EXPECT_TRUE(mempool_res.has_value()) << (mempool_res ? "" : mempool_res.error().message());

    // Balance reflects optimistic deduction while tx is unconfirmed
    EXPECT_EQ(fresh_manager.getBalance(), 0);
}

TEST_F(WalletManagerTest, MultiInputAndPqcSpendValidateInMempool) {
    ASSERT_TRUE(wallet->initializeNew().has_value());
    auto legacy_addr = wallet->generateNewAddress(AddressType::LEGACY).value();

    // Mine 4 blocks (4 BXC total) to legacy address
    for (int i = 0; i < 4; ++i) {
        auto tip = chain->tip();
        BlockHeader header;
        header.prev_hash = tip->hash();
        header.difficulty_target = chain->currentDifficulty();
        header.timestamp = tip->timestamp() + kTargetSpacing;
        const auto& pkh = legacy_addr.getHash();
        ByteVec p2pkh{std::byte{0x76}, std::byte{0xA9}, std::byte{0x14}};
        p2pkh.insert(p2pkh.end(), pkh.begin(), pkh.end());
        p2pkh.push_back(std::byte{0x88});
        p2pkh.push_back(std::byte{0xAC});
        std::vector<Transaction> txs;
        txs.push_back(createCoinbaseTx(chain->height() + 1, Chain::blockReward(1), p2pkh));
        auto blk = std::make_unique<Block>(std::move(header), std::move(txs));
        blk->mutableHeader().merkle_root = blk->computeMerkleRoot();
        while (!crypto::meetsDifficulty(blk->hash(), blk->difficultyTarget())) {
            blk->setNonce(blk->nonce() + 1);
        }
        ASSERT_TRUE(chain->addBlock(std::move(blk)).has_value());
    }

    auto dest = wallet->generateNewAddress(AddressType::LEGACY).value();
    auto tx3bxc = wallet_manager->createTransaction(dest, 300000000, 1000);
    ASSERT_TRUE(tx3bxc.has_value());
    Mempool mempool(*chain);
    auto r1 = mempool.addTransaction(std::move(*tx3bxc.value()));
    EXPECT_TRUE(r1.has_value()) << (r1 ? "" : r1.error().message());

    // Test Wallet save/load across multiple LEGACY derivation indices (0, 1, 2)
    auto multi_wallet = std::make_shared<Wallet>();
    ASSERT_TRUE(multi_wallet->initializeNew().has_value());
    auto a0 = multi_wallet->generateNewAddress(AddressType::LEGACY).value();
    auto a1 = multi_wallet->generateNewAddress(AddressType::LEGACY).value();
    auto a2 = multi_wallet->generateNewAddress(AddressType::LEGACY).value();
    std::string tmp_w = "tmp_multi_wallet.dat";
    ASSERT_TRUE(multi_wallet->save(tmp_w).has_value());

    auto reloaded = std::make_shared<Wallet>();
    ASSERT_TRUE(reloaded->load(tmp_w).has_value());
    std::filesystem::remove(tmp_w);

    for (const auto& addr : {a0, a1, a2}) {
        auto pub = reloaded->getPublicKey(addr);
        ASSERT_TRUE(pub.has_value());
        EXPECT_EQ(Address::fromPublicKey(pub.value()), addr);

        auto t = chain->tip();
        BlockHeader h;
        h.prev_hash = t->hash();
        h.difficulty_target = chain->currentDifficulty();
        h.timestamp = t->timestamp() + kTargetSpacing;
        const auto& pkh = addr.getHash();
        ByteVec p2pkh{std::byte{0x76}, std::byte{0xA9}, std::byte{0x14}};
        p2pkh.insert(p2pkh.end(), pkh.begin(), pkh.end());
        p2pkh.push_back(std::byte{0x88});
        p2pkh.push_back(std::byte{0xAC});
        std::vector<Transaction> txs;
        txs.push_back(createCoinbaseTx(chain->height() + 1, Chain::blockReward(1), p2pkh));
        auto b = std::make_unique<Block>(std::move(h), std::move(txs));
        b->mutableHeader().merkle_root = b->computeMerkleRoot();
        while (!crypto::meetsDifficulty(b->hash(), b->difficultyTarget())) {
            b->setNonce(b->nonce() + 1);
        }
        ASSERT_TRUE(chain->addBlock(std::move(b)).has_value());
    }
    WalletManager reloaded_mgr(reloaded, *chain);
    EXPECT_EQ(reloaded_mgr.getBalance(), 3 * Chain::blockReward(1));
    auto spend_all = reloaded_mgr.createTransaction(dest, 250000000, 1000);
    ASSERT_TRUE(spend_all.has_value());
    auto r_reloaded = mempool.addTransaction(std::move(*spend_all.value()));
    EXPECT_TRUE(r_reloaded.has_value()) << (r_reloaded ? "" : r_reloaded.error().message());

    // Verify 25 consecutive HD derivation indices match pubkey hash & script evaluation
    for (int k = 0; k < 25; ++k) {
        auto ak = reloaded->generateNewAddress(AddressType::LEGACY).value();
        auto pk = reloaded->getPublicKey(ak).value();
        EXPECT_LE(pk.size(), 75u);
        EXPECT_EQ(Address::fromPublicKey(pk), ak) << "Mismatch at k=" << k;
    }

    // Test isolated PQC (Dilithium2) UTXO spend via OP_PUSHDATA2 & revertPendingSpend
    auto pqc_wallet = std::make_shared<Wallet>();
    ASSERT_TRUE(pqc_wallet->initializeNew().has_value());
    auto pqc_addr = pqc_wallet->generateNewAddress(AddressType::PQC).value();
    auto tip = chain->tip();
    BlockHeader pqc_hdr;
    pqc_hdr.prev_hash = tip->hash();
    pqc_hdr.difficulty_target = chain->currentDifficulty();
    pqc_hdr.timestamp = tip->timestamp() + kTargetSpacing;
    const auto& pqc_pkh = pqc_addr.getHash();
    ByteVec pqc_p2pkh{std::byte{0x76}, std::byte{0xA9}, std::byte{0x14}};
    pqc_p2pkh.insert(pqc_p2pkh.end(), pqc_pkh.begin(), pqc_pkh.end());
    pqc_p2pkh.push_back(std::byte{0x88});
    pqc_p2pkh.push_back(std::byte{0xAC});
    std::vector<Transaction> pqc_txs;
    pqc_txs.push_back(createCoinbaseTx(chain->height() + 1, Chain::blockReward(1), pqc_p2pkh));
    auto pqc_blk = std::make_unique<Block>(std::move(pqc_hdr), std::move(pqc_txs));
    pqc_blk->mutableHeader().merkle_root = pqc_blk->computeMerkleRoot();
    while (!crypto::meetsDifficulty(pqc_blk->hash(), pqc_blk->difficultyTarget())) {
        pqc_blk->setNonce(pqc_blk->nonce() + 1);
    }
    ASSERT_TRUE(chain->addBlock(std::move(pqc_blk)).has_value());

    WalletManager pqc_mgr(pqc_wallet, *chain);
    EXPECT_EQ(pqc_mgr.getBalance(), Chain::blockReward(1));
    auto pqc_spend = pqc_mgr.createTransaction(dest, 50000000, 1000);
    ASSERT_TRUE(pqc_spend.has_value());
    EXPECT_EQ(pqc_mgr.getBalance(), 0);

    std::vector<TxOutPoint> spent_pts;
    for (const auto& in : pqc_spend.value()->inputs()) {
        spent_pts.push_back(in.prev_output);
    }
    auto r_pqc = mempool.addTransaction(std::move(*pqc_spend.value()));
    EXPECT_TRUE(r_pqc.has_value()) << (r_pqc ? "" : r_pqc.error().message());

    // Confirm revertPendingSpend restores balance if a broadcast had failed
    pqc_mgr.revertPendingSpend(spent_pts);
    EXPECT_EQ(pqc_mgr.getBalance(), Chain::blockReward(1));
}

TEST_F(WalletManagerTest, Miner10BlocksAndSend5BxcToRemoteAddress) {
    // Replicate exact live workflow: load wallet (or init new), generate address, mine 10 blocks via mining::Miner, send 5 BXC
    auto w = std::make_shared<Wallet>();
    std::string live_wallet = "C:/Users/SAYAN/Project/BlockCore/wallet-ui/src-tauri/data/wallet.dat";
    if (std::filesystem::exists(live_wallet)) {
        ASSERT_TRUE(w->load(live_wallet).has_value());
    } else {
        ASSERT_TRUE(w->initializeNew().has_value());
    }
    auto addr0 = w->generateNewAddress(AddressType::LEGACY).value();
    auto addr1 = w->generateNewAddress(AddressType::LEGACY).value();

    Mempool mp(*chain);
    chain->onBlockAccepted([&mp](const SharedBlock& b, BlockHeight) {
        mp.removeConfirmed(*b);
    });
    WalletManager mgr(w, *chain);
    mining::Miner miner(*chain, mp);
    for (int i = 0; i < 10; ++i) {
        auto blk = miner.generateBlock(i % 2 == 0 ? addr0 : addr1);
        ASSERT_TRUE(blk.has_value());
    }
    EXPECT_EQ(mgr.getBalance(), 10 * Chain::blockReward(1));

    auto dest_res = Address::fromString("C2DrXkpssnFk52L318fpEsyeK9E8vdc4go");
    ASSERT_TRUE(dest_res.has_value());
    auto tx_res = mgr.createTransaction(dest_res.value(), 500000000, 1000);
    ASSERT_TRUE(tx_res.has_value());
    auto add_res = mp.addTransaction(std::move(*tx_res.value()));
    EXPECT_TRUE(add_res.has_value()) << (add_res ? "" : add_res.error().message());

    // Also test mixed LEGACY + PQC multi-input spend
    auto pqc_a = w->generateNewAddress(AddressType::PQC).value();
    for (int i = 0; i < 3; ++i) {
        ASSERT_TRUE(miner.generateBlock(pqc_a).has_value());
    }
    auto mixed_tx = mgr.createTransaction(dest_res.value(), 600000000, 1000);
    ASSERT_TRUE(mixed_tx.has_value());
    auto mixed_res = mp.addTransaction(std::move(*mixed_tx.value()));
    EXPECT_TRUE(mixed_res.has_value()) << (mixed_res ? "" : mixed_res.error().message());
}

TEST_F(WalletManagerTest, ConcurrentAddressGenerationDoesNotCorruptKeyMap) {
    auto w = std::make_shared<Wallet>();
    ASSERT_TRUE(w->initializeNew().has_value());

    constexpr int kThreads = 8;
    constexpr int kPerThread = 3;
    std::vector<Address> generated;
    std::mutex gen_mutex;

    {
        std::vector<std::jthread> threads;
        threads.reserve(kThreads);
        for (int t = 0; t < kThreads; ++t) {
            threads.emplace_back([&]() {
                for (int k = 0; k < kPerThread; ++k) {
                    auto addr_res = w->generateNewAddress(AddressType::LEGACY);
                    ASSERT_TRUE(addr_res.has_value());
                    auto pub_res = w->getPublicKey(addr_res.value());
                    ASSERT_TRUE(pub_res.has_value());
                    EXPECT_EQ(Address::fromPublicKey(pub_res.value()), addr_res.value());
                    std::lock_guard<std::mutex> lock(gen_mutex);
                    generated.push_back(addr_res.value());
                }
            });
        }
    }

    ASSERT_EQ(generated.size(), static_cast<size_t>(kThreads * kPerThread));

    Mempool mp(*chain);
    chain->onBlockAccepted([&mp](const SharedBlock& b, BlockHeight) {
        mp.removeConfirmed(*b);
    });
    WalletManager mgr(w, *chain);
    mining::Miner miner(*chain, mp);
    for (const auto& addr : generated) {
        ASSERT_TRUE(miner.generateBlock(addr).has_value());
    }
    EXPECT_EQ(mgr.getBalance(), static_cast<Amount>(generated.size()) * Chain::blockReward(1));

    // Spend almost all UTXOs (forces signing across all concurrently generated addresses)
    auto tx_res = mgr.createTransaction(generated.front(),
                                        static_cast<Amount>(generated.size() - 1) * Chain::blockReward(1) + 50000000,
                                        1000);
    ASSERT_TRUE(tx_res.has_value()) << (tx_res ? "" : tx_res.error().message());
    auto mp_res = mp.addTransaction(std::move(*tx_res.value()));
    EXPECT_TRUE(mp_res.has_value()) << (mp_res ? "" : mp_res.error().message());
}
