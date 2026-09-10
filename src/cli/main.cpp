// ==============================================================================
// BlockCore — Node Entry Point
// ==============================================================================

#include "blockcore/core/Chain.hpp"
#include "blockcore/core/Mempool.hpp"
#include "blockcore/core/Miner.hpp"
#include "blockcore/storage/MemoryStorage.hpp"
#include "blockcore/net/AsioNetworkProtocol.hpp"
#include "blockcore/util/Logger.hpp"
#include "blockcore/util/ThreadPool.hpp"

#include <CLI/CLI.hpp>
#include <atomic>
#include <csignal>
#include <iostream>
#include <memory>
#include <thread>
#include <vector>

using namespace blockchain;

// Global shutdown flag
std::atomic<bool> g_shutdown_requested{false};

void signalHandler(int signum) {
    std::cout << "\n[!] Signal " << signum << " received. Initiating graceful shutdown...\n";
    g_shutdown_requested.store(true);
}

int main(int argc, char** argv) {
    // --- Signal Handling ---
    std::signal(SIGINT, signalHandler);
    std::signal(SIGTERM, signalHandler);
    
    FILE* f = fopen("debug_start.txt", "w");
    if (f) { fprintf(f, "Started main\n"); fclose(f); }


    // --- CLI Parsing ---
    CLI::App app{"BlockCore Node - P2P Blockchain implementation"};

    std::uint16_t port = kDefaultP2PPort;
    std::string data_dir = "";
    std::vector<std::string> seed_nodes;
    bool debug_log = false;

    app.add_option("-p,--port", port, "P2P listen port")
       ->default_val(kDefaultP2PPort);
       
    app.add_option("-d,--datadir", data_dir, "Data directory for blocks and logs")
       ->default_val("");

    app.add_option("-s,--seed", seed_nodes, "Seed node(s) to connect to (format: host:port)");

    bool mine_flag = false;
    app.add_flag("-m,--mine", mine_flag, "Enable Proof-of-Work mining");

    app.add_flag("--debug", debug_log, "Enable debug logging");

    CLI11_PARSE(app, argc, argv);

    // --- Initialization ---
    auto log_level = debug_log ? util::LogLevel::kDebug : util::LogLevel::kInfo;
    util::Logger::instance().initialize(data_dir, true, log_level);

    LOG_INFO("========================================");
    LOG_INFO(" Starting BlockCore Node v" + std::to_string(kProtocolVersion));
    LOG_INFO("========================================");

    try {
        // 1. ThreadPool (Workers)
        util::ThreadPool workers;
        LOG_INFO("Initialized thread pool with " + std::to_string(workers.workerCount()) + " workers");

        // 2. Storage
        auto storage = std::make_shared<core::MemoryStorage>();
        if (auto res = storage->open(data_dir); !res) {
            LOG_FATAL("Failed to open storage: " + std::string(res.error().message()));
            return 1;
        }

        // 3. Chain & Mempool
        core::Chain chain;
        if (auto res = chain.initialize(storage); !res) {
            LOG_FATAL("Failed to initialize chain: " + std::string(res.error().message()));
            return 1;
        }
        
        core::Mempool mempool(chain);
        LOG_INFO("Ledger initialized at height " + std::to_string(chain.height()));

        // 4. Networking
        net::AsioNetworkProtocol network(chain, mempool, workers);
        if (auto res = network.start(port, seed_nodes); !res) {
            LOG_FATAL("Failed to start networking: " + std::string(res.error().message()));
            return 1;
        }

        // --- Hook Events ---
        
        // When we receive a block from the network, add it to the chain
        network.onBlockReceived([&chain](std::unique_ptr<core::Block> block, const net::PeerInfo& peer) {
            LOG_INFO("Received block from peer " + peer.address);
            auto res = chain.addBlock(std::move(block));
            if (!res) {
                // If it's just a duplicate from broadcast, lower severity or ignore
                if (res.error() == blockchain::ErrorCode::kDuplicateBlock) return;
                
                std::string msg(res.error().message());
                if (msg.empty()) msg = "code " + std::to_string(static_cast<int>(res.error().code()));
                LOG_WARN("Rejected block from peer " + peer.address + ": " + msg);
            }
        });

        // When the chain accepts a new block (mined or received), broadcast it to peers
        chain.onBlockAccepted([&network](const core::SharedBlock& block, BlockHeight height) {
            LOG_INFO("Chain accepted block at height " + std::to_string(height));
            network.broadcastBlock(block);
        });

        // 5. Miner
        std::unique_ptr<core::Miner> miner;
        if (mine_flag) {
            miner = std::make_unique<core::Miner>(chain, mempool);
            
            PublicKey key(33, Byte{0});
            // If user provided a key (hex), we could parse it, but for now we just use a dummy key
            // unless we want to parse it. Let's just use dummy zeros if not provided.
            miner->start(key, "Mined by BlockCore Node");
            LOG_INFO("Miner started.");
        }

        // --- Main Loop ---
        while (!g_shutdown_requested.load()) {
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }

        // --- Graceful Shutdown ---
        if (miner && miner->isMining()) {
            LOG_INFO("Stopping miner...");
            miner->stop();
        }

        LOG_INFO("Shutting down network protocol...");
        network.stop();

        LOG_INFO("Draining thread pool...");
        workers.shutdown();

        LOG_INFO("Closing storage...");
        storage->close();

        LOG_INFO("Shutdown complete. Goodbye!");

    } catch (const std::exception& e) {
        LOG_FATAL(std::string("Unhandled exception: ") + e.what());
        return 1;
    }

    util::Logger::instance().shutdown();
    return 0;
}
