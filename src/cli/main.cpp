// ==============================================================================
// BlockCore — Node Entry Point
// ==============================================================================

#include "blockcore/core/Chain.hpp"
#include "blockcore/core/Mempool.hpp"
#include "blockcore/core/Miner.hpp"
#include "blockcore/core/NetworkParams.hpp"
#include "blockcore/storage/LevelDbStorage.hpp"
#include "blockcore/net/AsioNetworkProtocol.hpp"
#include "blockcore/util/Logger.hpp"
#include "blockcore/util/ThreadPool.hpp"
#include "blockcore/wallet/Wallet.hpp"
#include "blockcore/wallet/WalletManager.hpp"
#include "blockcore/rpc/RpcServer.hpp"

#include "blockcore/util/Config.hpp"
#include <CLI/CLI.hpp>
#include <atomic>
#include <csignal>
#include <iostream>
#include <memory>
#include <thread>
#include <vector>
#include <filesystem>

#ifdef _WIN32
#include <windows.h>
#else
#include <unistd.h>
#endif

using namespace blockchain;

// Global shutdown flag
std::atomic<bool> g_shutdown_requested{false};

void signalHandler(int signum) {
    std::cout << "\n[!] Signal " << signum << " received. Initiating graceful shutdown...\n";
    g_shutdown_requested.store(true);
}

void daemonize(int argc, char** argv) {
#ifdef _WIN32
    // On Windows, if we are already detached or started with a specific flag, we skip.
    // For simplicity, we just use FreeConsole to detach from the current terminal.
    // To truly return the command prompt to the user, one should start a new detached process.
    // We will spawn a new process without the --daemon flag and exit.
    
    std::string cmd = argv[0];
    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg != "--daemon" && arg != "-daemon") {
            cmd += " " + arg;
        }
    }
    // Add a secret flag to prevent infinite spawning
    cmd += " --daemon-child";
    
    STARTUPINFOA si;
    PROCESS_INFORMATION pi;
    ZeroMemory(&si, sizeof(si));
    si.cb = sizeof(si);
    ZeroMemory(&pi, sizeof(pi));
    
    if (CreateProcessA(NULL, cmd.data(), NULL, NULL, FALSE, DETACHED_PROCESS | CREATE_NO_WINDOW, NULL, NULL, &si, &pi)) {
        exit(0); // Parent exits immediately
    }
#else
    if (daemon(1, 0) != 0) {
        exit(1);
    }
#endif
}

int main(int argc, char** argv) {
    // --- Signal Handling ---
    std::signal(SIGINT, signalHandler);
    std::signal(SIGTERM, signalHandler);
    
    // --- CLI Parsing ---
    CLI::App app{"BlockCore Node - P2P Blockchain implementation"};

    std::uint16_t port = core::NetworkParams::active().defaultPort();
    std::string data_dir = "./data";
    std::string conf_file = "";
    std::vector<std::string> seed_nodes;
    bool debug_log = false;
    bool daemon_mode = false;
    bool daemon_child = false; // Internal flag for Windows
    bool is_testnet = false;

    app.add_flag("--testnet", is_testnet, "Run on the test network");
    app.add_option("-p,--port", port, "P2P listen port (overrides network default)");
    
    uint16_t rpc_port = 0;
    app.add_option("--rpcport", rpc_port, "RPC listen port (overrides network default)");
       
    app.add_option("-d,--datadir", data_dir, "Data directory for blocks and logs");

    app.add_option("-c,--conf", conf_file, "Path to blockcore.conf (default: <datadir>/blockcore.conf)");

    app.add_option("-s,--seed", seed_nodes, "Seed node(s) to connect to (format: host:port)");

    bool mine_flag = false;
    app.add_flag("-m,--mine", mine_flag, "Enable Proof-of-Work mining");

    app.add_flag("--daemon", daemon_mode, "Run as a background daemon");
    app.add_flag("--daemon-child", daemon_child, "")->group(""); // Hidden flag

    bool wallet_info = false;
    app.add_flag("--wallet-info", wallet_info, "Show wallet information and exit");
    
    bool wallet_new_address = false;
    app.add_flag("--wallet-new-address", wallet_new_address, "Generate a new wallet address and exit");
    
    std::string wallet_send;
    app.add_option("--wallet-send", wallet_send, "Send BXC to an address (format: address,amount)");

    app.add_flag("--debug", debug_log, "Enable debug logging");

    CLI11_PARSE(app, argc, argv);

    // --- Config File Loading ---
    auto& config = util::Config::instance();
    
    // Resolve conf file path
    std::filesystem::path conf_path = conf_file.empty() ? std::filesystem::path(data_dir) / "blockcore.conf" : std::filesystem::path(conf_file);
    
    if (std::filesystem::exists(conf_path)) {
        config.load(conf_path);
    }
    
    // Apply CLI overrides to Config
    if (app.count("--datadir")) config.setOverride("datadir", data_dir);
    if (app.count("--port")) config.setOverride("port", std::to_string(port));
    if (app.count("--rpcport")) config.setOverride("rpcport", std::to_string(rpc_port));
    if (app.count("--daemon")) config.setOverride("daemon", "1");
    if (app.count("--debug")) config.setOverride("debug", "1");
    if (app.count("--testnet")) config.setOverride("testnet", "1");
    
    // Final resolution of parameters
    data_dir = config.getString("datadir", data_dir);
    is_testnet = config.getBool("testnet", is_testnet);
    
    if (is_testnet) {
        core::NetworkParams::setActiveNetwork(core::NetworkType::kTestnet);
    }
    
    // Update default port if not overridden by CLI or conf
    if (!app.count("--port") && !config.hasKey("port")) {
        port = core::NetworkParams::active().defaultPort();
    } else {
        port = static_cast<std::uint16_t>(config.getInt("port", port));
    }
    
    daemon_mode = config.getBool("daemon", daemon_mode);
    debug_log = config.getBool("debug", debug_log);

    // Daemonize if requested
    if (daemon_mode && !daemon_child) {
        daemonize(argc, argv);
    }

    // --- Initialization ---
    auto log_level = debug_log ? util::LogLevel::kDebug : util::LogLevel::kInfo;
    util::Logger::instance().initialize(data_dir, !daemon_mode && !daemon_child, log_level);

    LOG_INFO("========================================");
    LOG_INFO(" Starting BlockCore Node v" + std::to_string(kProtocolVersion));
    LOG_INFO("========================================");

    try {
        // 1. ThreadPool (Workers)
        util::ThreadPool workers;
        LOG_INFO("Initialized thread pool with " + std::to_string(workers.workerCount()) + " workers");

        // 2. Storage
        auto storage = std::make_shared<storage::LevelDbStorage>();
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

        // 3.5 Wallet
        auto wallet = std::make_shared<wallet::Wallet>();
        std::string wallet_path = data_dir.empty() ? "wallet.dat" : data_dir + "/wallet.dat";
        auto load_res = wallet->load(wallet_path);
        if (!load_res) {
            if (load_res.error().code() == ErrorCode::kStorageReadFailed) {
                // Initialize a new wallet
                if (auto init_res = wallet->initializeNew(); init_res) {
                    LOG_INFO("New wallet initialized (saved to " + wallet_path + ")");
                    auto _ = wallet->save(wallet_path);
                } else {
                    LOG_WARN("Failed to initialize new wallet: " + std::string(init_res.error().message()));
                }
            } else {
                LOG_WARN("Failed to load wallet: " + std::string(load_res.error().message()));
            }
        }

        auto wallet_manager = std::make_shared<wallet::WalletManager>(wallet, chain);

        // Handle Wallet CLI Commands
        if (wallet_info) {
            auto addrs = wallet->getAddresses();
            std::cout << "\n--- Wallet Info ---\n";
            std::cout << "Addresses: " << addrs.size() << "\n";
            for (const auto& addr : addrs) {
                std::cout << "  - " << addr.toString() << "\n";
            }
            std::cout << "Balance: " << wallet_manager->getBalance() << " satoshis\n";
            std::cout << "-------------------\n\n";
            return 0;
        }

        if (wallet_new_address) {
            if (wallet->getMnemonic().empty()) {
                if (auto init_res = wallet->initializeNew(); init_res) {
                    std::cout << "\n[!] NEW WALLET INITIALIZED\n";
                    std::cout << "Mnemonic Phrase: " << wallet->getMnemonic() << "\n";
                    std::cout << "SAVE THIS PHRASE. IT CANNOT BE RECOVERED.\n\n";
                } else {
                    LOG_FATAL("Failed to initialize wallet: " + std::string(init_res.error().message()));
                    return 1;
                }
            }

            auto new_addr = wallet->generateNewAddress();
            if (new_addr) {
                std::cout << "New Address: " << new_addr.value().toString() << "\n";
                if (auto save_res = wallet->save(wallet_path); !save_res) {
                    LOG_ERROR("Failed to save wallet: " + std::string(save_res.error().message()));
                }
            } else {
                std::cout << "Failed to generate address: " << new_addr.error().message() << "\n";
            }
            return 0;
        }

        if (!wallet_send.empty()) {
            auto comma_pos = wallet_send.find(',');
            if (comma_pos == std::string::npos) {
                LOG_FATAL("Invalid --wallet-send format. Expected: address,amount");
                return 1;
            }
            std::string addr_str = wallet_send.substr(0, comma_pos);
            Amount amount = std::stoll(wallet_send.substr(comma_pos + 1));
            
            auto to_addr = core::Address::fromString(addr_str);
            if (!to_addr) {
                LOG_FATAL("Invalid destination address");
                return 1;
            }

            Amount fee = 1000; // Hardcoded default fee for now
            auto tx_res = wallet_manager->createTransaction(to_addr.value(), amount, fee);
            if (!tx_res) {
                LOG_FATAL("Failed to create transaction: " + std::string(tx_res.error().message()));
                return 1;
            }

            std::vector<core::TxOutPoint> spent_outpoints;
            spent_outpoints.reserve(tx_res.value()->inputs().size());
            for (const auto& in : tx_res.value()->inputs()) {
                spent_outpoints.push_back(in.prev_output);
            }

            if (auto add_res = mempool.addTransaction(std::move(*tx_res.value())); !add_res) {
                wallet_manager->revertPendingSpend(spent_outpoints);
                LOG_FATAL("Failed to add transaction to mempool: " + std::string(add_res.error().message()));
                return 1;
            }
            std::cout << "Transaction successfully broadcasted to mempool.\n";
            
            if (auto save_res = wallet->save(wallet_path); !save_res) {
                LOG_ERROR("Failed to save wallet: " + std::string(save_res.error().message()));
            }
            return 0;
        }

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

        // When we receive a transaction from the network, add it to the mempool
        network.onTransactionReceived([&mempool, &network](core::Transaction tx, const net::PeerInfo& peer) {
            LOG_DEBUG("Received transaction " + core::crypto::hashToHex(tx.hash()) + " from peer " + peer.address);
            
            auto tx_hash = tx.hash();
            
            if (auto res = mempool.addTransaction(std::move(tx)); res) {
                // If it was successfully added to the mempool (meaning it is valid and new), broadcast its inventory
                network.broadcastInvTx({tx_hash});
            } else {
                if (res.error() != blockchain::ErrorCode::kAlreadyExists) {
                    LOG_WARN("Rejected transaction from peer " + peer.address + ": " + std::string(res.error().message()));
                }
            }
        });

        // When the chain accepts a new block (mined or received), broadcast it to peers
        chain.onBlockAccepted([&network, &mempool](const core::SharedBlock& block, BlockHeight height) {
            LOG_INFO("Chain accepted block at height " + std::to_string(height));
            network.broadcastBlock(block);
            mempool.removeConfirmed(*block);
        });

        // 5. RPC Server
        rpc::RpcServer rpc_server(chain, mempool, wallet_manager, &network, workers);
        std::uint16_t final_rpc_port = static_cast<std::uint16_t>(config.getInt("rpcport", core::NetworkParams::active().defaultRpcPort()));
        rpc_server.start(final_rpc_port);

        // 6. Miner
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
        LOG_INFO("Stopping RPC server...");
        rpc_server.stop();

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
