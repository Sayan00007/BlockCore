#include "blockcore/rpc/RpcServer.hpp"
#include "blockcore/net/AsioNetworkProtocol.hpp"
#include "blockcore/core/Crypto.hpp"
#include "blockcore/core/Address.hpp"
#include "blockcore/util/Logger.hpp"
#include "blockcore/util/Config.hpp"

#include <httplib.h>
#include <nlohmann/json.hpp>

#include "blockcore/mining/Miner.hpp"
#include "blockcore/core/MerkleTree.hpp"

#include <thread>
#include <atomic>
#include <exception>

using json = nlohmann::json;

namespace blockchain::rpc {

// ==============================================================================
// JSON-RPC Error Codes (Standard)
// ==============================================================================
constexpr int RPC_INVALID_REQUEST = -32600;
constexpr int RPC_METHOD_NOT_FOUND = -32601;
constexpr int RPC_INVALID_PARAMS = -32602;
constexpr int RPC_INTERNAL_ERROR = -32603;

namespace {

/// Persists wallet state synchronously to the active `<datadir>/wallet.dat`
/// because AsioNetworkProtocol occupies ThreadPool workers with `ioc_.run()`.
void saveWalletToActiveDataDir(const wallet::Wallet& wallet, const char* caller) {
    std::string data_dir = util::Config::instance().getString("datadir", "./data");
    std::string wallet_path = data_dir.empty() ? "wallet.dat" : data_dir + "/wallet.dat";
    if (auto res = wallet.save(wallet_path); !res) {
        LOG_WARN("Failed to save " + wallet_path + " during " + caller);
    }
}

} // namespace

struct RpcServer::Impl {
    core::Chain& chain;
    core::Mempool& mempool;
    std::shared_ptr<wallet::WalletManager> wallet_manager;
    net::INetworkProtocol* network;
    util::ThreadPool& thread_pool;

    httplib::Server svr;
    std::jthread server_thread;
    std::atomic<bool> running{false};

    Impl(core::Chain& c, core::Mempool& mp, std::shared_ptr<wallet::WalletManager> wm,
         net::INetworkProtocol* net, util::ThreadPool& tp)
        : chain(c), mempool(mp), wallet_manager(std::move(wm)), network(net), thread_pool(tp) {}

    void handleRequest(const httplib::Request& req, httplib::Response& res);

    // RPC Handlers
    json getblockchaininfo(const json& params);
    json getblock(const json& params);
    json gettransaction(const json& params);
    json listunspent(const json& params);
    json sendrawtransaction(const json& params);
    json getpeerinfo(const json& params);
    json getnewaddress(const json& params);
    json getbalance(const json& params);
    json sendtoaddress(const json& params);
    json generatetoaddress(const json& params);
    json addnode(const json& params);
    json getmempoolinfo(const json& params);
    json getminingwork(const json& params);
    json submitblock(const json& params);
    json getmnemonic(const json& params);
    json importmnemonic(const json& params);
};

// ==============================================================================
// Construction / Destruction
// ==============================================================================

RpcServer::RpcServer(core::Chain& chain,
                     core::Mempool& mempool,
                     std::shared_ptr<wallet::WalletManager> wallet_manager,
                     net::INetworkProtocol* network,
                     util::ThreadPool& thread_pool)
    : impl_(std::make_unique<Impl>(chain, mempool, std::move(wallet_manager), network, thread_pool)) {

    impl_->svr.set_mount_point("/", "./web");

    impl_->svr.Post("/", [this](const httplib::Request& req, httplib::Response& res) {
        impl_->handleRequest(req, res);
    });

    // Handle CORS for RPC if needed (e.g., if someone hits the RPC from a different domain)
    impl_->svr.Options("/", [](const httplib::Request&, httplib::Response& res) {
        res.set_header("Access-Control-Allow-Origin", "*");
        res.set_header("Access-Control-Allow-Methods", "POST, OPTIONS");
        res.set_header("Access-Control-Allow-Headers", "Content-Type, Authorization");
        res.status = 200;
    });
}

RpcServer::~RpcServer() {
    stop();
}

void RpcServer::start(std::uint16_t port) {
    if (impl_->running.exchange(true)) return;

    impl_->server_thread = std::jthread([this, port]() {
        LOG_INFO("RPC Server listening on port " + std::to_string(port));
        impl_->svr.listen("127.0.0.1", port);
    });
}

void RpcServer::stop() {
    if (!impl_->running.exchange(false)) return;

    impl_->svr.stop();
    if (impl_->server_thread.joinable()) {
        impl_->server_thread.join();
    }
}

// ==============================================================================
// Request Handling
// ==============================================================================

namespace {
std::string base64_encode(const std::string &in) {
    std::string out;
    int val = 0, valb = -6;
    for (char c : in) {
        val = (val << 8) + static_cast<unsigned char>(c);
        valb += 8;
        while (valb >= 0) {
            out.push_back("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/"[(val >> valb) & 0x3F]);
            valb -= 6;
        }
    }
    if (valb > -6) out.push_back("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/"[((val << 8) >> (valb + 8)) & 0x3F]);
    while (out.size() % 4) out.push_back('=');
    return out;
}
} // namespace

void RpcServer::Impl::handleRequest(const httplib::Request& req, httplib::Response& res) {
    res.set_header("Content-Type", "application/json");
    res.set_header("Access-Control-Allow-Origin", "*");

    json response = {
        {"jsonrpc", "2.0"},
        {"id", nullptr}
    };

    auto& config = util::Config::instance();
    std::string rpcuser = config.getString("rpcuser");
    std::string rpcpassword = config.getString("rpcpassword");

    // Enforce basic auth if credentials are set
    if (!rpcuser.empty() && !rpcpassword.empty()) {
        std::string expected_auth = "Basic " + base64_encode(rpcuser + ":" + rpcpassword);
        if (!req.has_header("Authorization") || req.get_header_value("Authorization") != expected_auth) {
            res.status = 401;
            res.set_header("WWW-Authenticate", "Basic realm=\"BlockCore RPC\"");
            response["error"] = {{"code", RPC_INVALID_REQUEST}, {"message", "Unauthorized"}};
            res.body = response.dump();
            return;
        }
    }

    try {
        auto parsed = json::parse(req.body);

        if (!parsed.is_object() || parsed["jsonrpc"] != "2.0" || !parsed.contains("method")) {
            response["error"] = {{"code", RPC_INVALID_REQUEST}, {"message", "Invalid Request"}};
            res.body = response.dump();
            return;
        }

        if (parsed.contains("id")) {
            response["id"] = parsed["id"];
        }

        std::string method = parsed["method"];
        json params = parsed.contains("params") ? parsed["params"] : json::array();

        json result;
        if (method == "getblockchaininfo") {
            result = getblockchaininfo(params);
        } else if (method == "getblock") {
            result = getblock(params);
        } else if (method == "gettransaction") {
            result = gettransaction(params);
        } else if (method == "listunspent") {
            result = listunspent(params);
        } else if (method == "sendrawtransaction") {
            result = sendrawtransaction(params);
        } else if (method == "getpeerinfo") {
            result = getpeerinfo(params);
        } else if (method == "getnewaddress") {
            result = getnewaddress(params);
        } else if (method == "getbalance") {
            result = getbalance(params);
        } else if (method == "sendtoaddress") {
            result = sendtoaddress(params);
        } else if (method == "generatetoaddress") {
            result = generatetoaddress(params);
        } else if (method == "addnode") {
            result = addnode(params);
        } else if (method == "getmempoolinfo") {
            result = getmempoolinfo(params);
        } else if (method == "getminingwork") {
            result = getminingwork(params);
        } else if (method == "submitblock") {
            result = submitblock(params);
        } else if (method == "getmnemonic") {
            result = getmnemonic(params);
        } else if (method == "importmnemonic") {
            result = importmnemonic(params);
        } else {
            response["error"] = {{"code", RPC_METHOD_NOT_FOUND}, {"message", "Method not found"}};
            res.body = response.dump();
            return;
        }

        response["result"] = result;

    } catch (const json::parse_error&) {
        response["error"] = {{"code", RPC_INVALID_REQUEST}, {"message", "Parse error"}};
    } catch (const std::exception& e) {
        response["error"] = {{"code", RPC_INTERNAL_ERROR}, {"message", e.what()}};
    }

    res.body = response.dump();
}

// ==============================================================================
// RPC Methods
// ==============================================================================

json RpcServer::Impl::getblockchaininfo(const json&) {
    json info;
    info["blocks"] = chain.height();
    
    auto tip = chain.tip();
    if (tip) {
        info["bestblockhash"] = core::crypto::hashToHex(tip->hash());
    } else {
        info["bestblockhash"] = nullptr;
    }
    
    return info;
}

json RpcServer::Impl::getblock(const json& params) {
    if (params.empty()) {
        throw std::invalid_argument("Expected block hash");
    }
    
    std::string hash_str = params[0].get<std::string>();
    auto hash_res = core::crypto::hexToHash(hash_str);
    if (!hash_res.has_value()) {
        throw std::invalid_argument("Invalid block hash format");
    }
    
    auto block = chain.getBlockByHash(hash_res.value());
    if (!block) {
        throw std::runtime_error("Block not found");
    }
    
    json block_json;
    block_json["hash"] = hash_str;
    block_json["version"] = block.value()->header().version;
    block_json["prevblockhash"] = core::crypto::hashToHex(block.value()->header().prev_hash);
    block_json["merkleroot"] = core::crypto::hashToHex(block.value()->header().merkle_root);
    block_json["timestamp"] = block.value()->header().timestamp;
    block_json["difficulty"] = block.value()->header().difficulty_target;
    block_json["nonce"] = block.value()->header().nonce;
    
    json tx_hashes = json::array();
    for (const auto& tx : block.value()->transactions()) {
        tx_hashes.push_back(core::crypto::hashToHex(tx.hash()));
    }
    block_json["tx"] = tx_hashes;
    
    return block_json;
}

json RpcServer::Impl::gettransaction(const json& params) {
    if (params.empty()) {
        throw std::invalid_argument("Expected transaction hash");
    }
    
    std::string hash_str = params[0].get<std::string>();
    auto hash_res = core::crypto::hexToHash(hash_str);
    if (!hash_res.has_value()) {
        throw std::invalid_argument("Invalid transaction hash format");
    }
    
    // Check mempool first
    auto tx_opt = mempool.getTransaction(hash_res.value());
    if (tx_opt) {
        json tx_json;
        tx_json["hash"] = hash_str;
        tx_json["confirmations"] = 0;
        
        json inputs = json::array();
        for (const auto& in : tx_opt->inputs()) {
            json in_obj;
            in_obj["txid"] = core::crypto::hashToHex(in.prev_output.tx_hash);
            in_obj["vout"] = in.prev_output.output_index;
            inputs.push_back(in_obj);
        }
        tx_json["vin"] = inputs;
        
        json outputs = json::array();
        for (const auto& out : tx_opt->outputs()) {
            json out_obj;
            out_obj["value"] = out.value;
            out_obj["scriptPubKey"] = "TODO";
            outputs.push_back(out_obj);
        }
        tx_json["vout"] = outputs;
        
        return tx_json;
    }
    
    // We would check the chain/storage here if we had a tx index
    throw std::runtime_error("Transaction not found in mempool");
}

json RpcServer::Impl::listunspent(const json& params) {
    if (params.empty()) {
        throw std::invalid_argument("Expected address");
    }
    
    std::string address_str = params[0].get<std::string>();
    auto addr_res = core::Address::fromString(address_str);
    if (!addr_res.has_value()) {
        throw std::invalid_argument("Invalid address format");
    }
    
    auto utxos = chain.getUtxosByAddress(addr_res.value());
    
    json result = json::array();
    for (const auto& [outpoint, entry] : utxos) {
        json u_json;
        u_json["txid"] = core::crypto::hashToHex(outpoint.tx_hash);
        u_json["vout"] = outpoint.output_index;
        u_json["amount"] = entry.output.value;
        u_json["scriptPubKey"] = "TODO";
        u_json["confirmations"] = chain.height() - entry.block_height + 1;
        result.push_back(u_json);
    }
    
    return result;
}

json RpcServer::Impl::sendrawtransaction(const json& params) {
    if (params.empty()) {
        throw std::invalid_argument("Expected raw transaction hex");
    }
    
    std::string hex_str = params[0].get<std::string>();
    if (hex_str.size() % 2 != 0) {
        throw std::invalid_argument("Invalid hex format");
    }
    
    blockchain::ByteVec bytes;
    bytes.reserve(hex_str.size() / 2);
    for (size_t i = 0; i < hex_str.size(); i += 2) {
        auto hexVal = [](char c) -> int {
            if (c >= '0' && c <= '9') return c - '0';
            if (c >= 'a' && c <= 'f') return 10 + (c - 'a');
            if (c >= 'A' && c <= 'F') return 10 + (c - 'A');
            return -1;
        };
        int h = hexVal(hex_str[i]);
        int l = hexVal(hex_str[i+1]);
        if (h == -1 || l == -1) throw std::invalid_argument("Invalid hex characters");
        bytes.push_back(static_cast<std::byte>((h << 4) | l));
    }
    
    auto tx_res = core::Transaction::deserialize(bytes);
    if (!tx_res.has_value()) {
        throw std::invalid_argument("Failed to decode transaction");
    }
    
    auto tx = std::move(tx_res.value().first);
    std::string tx_hash = core::crypto::hashToHex(tx.hash());
    
    if (network) {
        std::vector<blockchain::Hash256> tx_hashes;
        tx_hashes.push_back(tx.hash());
        network->broadcastInvTx(tx_hashes);
    }
    
    if (auto res = mempool.addTransaction(std::move(tx)); !res) {
        throw std::runtime_error("Failed to add transaction to mempool: " + std::string(res.error().message()));
    }
    
    return tx_hash;
}

json RpcServer::Impl::getpeerinfo(const json&) {
    json info = json::array();
    
    if (network) {
        auto peers = network->connectedPeers();
        for (const auto& p : peers) {
            json peer_obj;
            peer_obj["id"] = p.node_id;
            peer_obj["address"] = p.address;
            info.push_back(peer_obj);
        }
    }
    
    return info;
}

json RpcServer::Impl::getnewaddress(const json& params) {
    if (!wallet_manager || !wallet_manager->getWallet()) {
        throw std::runtime_error("Wallet is not loaded");
    }

    core::AddressType type = core::AddressType::LEGACY;
    if (params.is_array() && params.size() > 0) {
        std::string type_str = params[0].get<std::string>();
        if (type_str == "pqc") {
            type = core::AddressType::PQC;
        } else if (type_str == "legacy") {
            type = core::AddressType::LEGACY;
        } else {
            throw std::runtime_error("Invalid address type. Use 'legacy' or 'pqc'");
        }
    }

    auto addr_res = wallet_manager->getWallet()->generateNewAddress(type);
    if (!addr_res.has_value()) {
        throw std::runtime_error("Failed to generate address");
    }

    saveWalletToActiveDataDir(*wallet_manager->getWallet(), "getnewaddress RPC");

    return addr_res.value().toString();
}

json RpcServer::Impl::getbalance(const json&) {
    if (!wallet_manager) {
        throw std::runtime_error("Wallet is not loaded");
    }
    Amount balance = wallet_manager->getBalance();
    std::string str = std::to_string(balance);
    int insertPosition = static_cast<int>(str.length()) - 3;
    while (insertPosition > 0) {
        str.insert(static_cast<size_t>(insertPosition), ",");
        insertPosition -= 3;
    }
    return str;
}

json RpcServer::Impl::sendtoaddress(const json& params) {
    if (!wallet_manager) {
        throw std::runtime_error("Wallet is not loaded");
    }

    if (!params.is_array() || params.size() < 2) {
        throw std::invalid_argument("Expected parameters: [address, amount]");
    }

    std::string address_str = params[0].get<std::string>();
    Amount amount = static_cast<Amount>(params[1].get<std::uint64_t>());

    auto to_addr_res = core::Address::fromString(address_str);
    if (!to_addr_res.has_value()) {
        throw std::invalid_argument("Invalid recipient address");
    }

    Amount fee = 1000;
    auto tx_res = wallet_manager->createTransaction(to_addr_res.value(), amount, fee);
    if (!tx_res.has_value()) {
        throw std::runtime_error("Failed to create transaction: " + std::string(tx_res.error().message()));
    }

    auto tx = std::move(*tx_res.value());
    std::string tx_hash = core::crypto::hashToHex(tx.hash());

    std::vector<core::TxOutPoint> spent_outpoints;
    spent_outpoints.reserve(tx.inputs().size());
    for (const auto& in : tx.inputs()) {
        spent_outpoints.push_back(in.prev_output);
    }

    // Add to local mempool (move tx); revert optimistic spend if rejected
    Hash256 raw_hash = tx.hash();
    if (auto res = mempool.addTransaction(std::move(tx)); !res) {
        wallet_manager->revertPendingSpend(spent_outpoints);
        throw std::runtime_error("Failed to add transaction to mempool: " + std::string(res.error().message()));
    }

    // Broadcast the transaction's inventory to peers
    if (network) {
        network->broadcastInvTx({raw_hash});
    }

    return tx_hash;
}

json RpcServer::Impl::addnode(const json& params) {
    if (!network) {
        throw std::runtime_error("Networking is disabled");
    }
    
    if (!params.is_array() || params.empty()) {
        throw std::invalid_argument("Expected parameters: [host:port]");
    }
    
    std::string endpoint = params[0].get<std::string>();
    auto colon_pos = endpoint.find_last_of(':');
    if (colon_pos == std::string::npos || colon_pos + 1 >= endpoint.length()) {
        throw std::invalid_argument("Invalid endpoint format. Expected: host:port");
    }
    
    std::string host = endpoint.substr(0, colon_pos);
    std::uint16_t port = 0;
    try {
        port = static_cast<std::uint16_t>(std::stoul(endpoint.substr(colon_pos + 1)));
    } catch (...) {
        throw std::invalid_argument("Invalid port");
    }
    
    // Attempt connection
    auto asio_net = dynamic_cast<net::AsioNetworkProtocol*>(network);
    if (asio_net) {
        asio_net->connectToPeer(host, port);
        return true;
    }
    
    throw std::runtime_error("Network protocol does not support addnode");
}

json RpcServer::Impl::getmempoolinfo(const json&) {
    json info;
    info["size"] = mempool.size();
    return info;
}

json RpcServer::Impl::generatetoaddress(const json& params) {
    if (params.size() < 1) {
        throw std::invalid_argument("Missing parameters: num_blocks");
    }

    // Optional address
    core::Address addr;
    if (params.size() > 1) {
        auto addr_res = core::Address::fromString(params[1].get<std::string>());
        if (!addr_res.has_value()) {
            throw std::invalid_argument("Invalid address format");
        }
        addr = addr_res.value();
    } else {
        // Just use a new address from the wallet
        auto addr_res = wallet_manager->getWallet()->generateNewAddress();
        if (!addr_res.has_value()) {
            throw std::runtime_error("Failed to generate wallet address for mining");
        }
        addr = addr_res.value();
    }

    uint32_t num_blocks = params[0].get<uint32_t>();
    
    mining::Miner miner(chain, mempool);
    
    json hashes = json::array();
    
    for (uint32_t i = 0; i < num_blocks; ++i) {
        auto block = miner.generateBlock(addr);
        if (!block) {
            throw std::runtime_error("Failed to generate block");
        }
        hashes.push_back(core::crypto::hashToHex(block.value()->hash()));
    }
    
    return hashes;
}


json RpcServer::Impl::getminingwork(const json& params) {
    if (params.empty()) {
        throw std::invalid_argument("Missing parameters: reward_address");
    }
    
    auto addr_res = core::Address::fromString(params[0].get<std::string>());
    if (!addr_res.has_value()) {
        throw std::invalid_argument("Invalid reward address format");
    }
    auto addr = addr_res.value();
    
    auto best_block = chain.tip();
    uint32_t height = static_cast<uint32_t>(chain.height() + 1);
    
    core::BlockHeader header;
    header.version = 1;
    header.prev_hash = (best_block) ? best_block->hash() : blockchain::kNullHash;
    header.timestamp = static_cast<uint32_t>(std::chrono::duration_cast<std::chrono::seconds>(
        std::chrono::system_clock::now().time_since_epoch()).count());
    header.difficulty_target = chain.currentDifficulty();
    
    std::vector<core::Transaction> txs;
    auto coinbase = mining::Miner::createCoinbaseTx(addr, height);
    txs.push_back(std::move(*coinbase));
    
    auto pending_txs = mempool.getPendingTransactions();
    for (const auto* tx : pending_txs) {
        txs.push_back(tx->clone());
    }
    
    header.merkle_root = core::computeMerkleRoot(std::span<const core::Transaction>(txs));
    
    json result;
    result["version"] = header.version;
    result["prev_hash"] = core::crypto::hashToHex(header.prev_hash);
    result["merkle_root"] = core::crypto::hashToHex(header.merkle_root);
    result["timestamp"] = header.timestamp;
    result["difficulty_target"] = header.difficulty_target;
    
    json tx_arr = json::array();
    for (const auto& tx : txs) {
        blockchain::ByteVec tx_bytes;
        tx.serialize(tx_bytes);
        std::string hex_str;
        for (auto b : tx_bytes) {
            char buf[3];
            snprintf(buf, sizeof(buf), "%02x", static_cast<unsigned char>(b));
            hex_str += buf;
        }
        tx_arr.push_back(hex_str);
    }
    result["transactions"] = tx_arr;
    
    return result;
}

json RpcServer::Impl::submitblock(const json& params) {
    if (params.empty()) {
        throw std::invalid_argument("Expected block hex");
    }
    
    std::string hex_str = params[0].get<std::string>();
    if (hex_str.size() % 2 != 0) {
        throw std::invalid_argument("Invalid hex format");
    }
    
    blockchain::ByteVec bytes;
    bytes.reserve(hex_str.size() / 2);
    for (size_t i = 0; i < hex_str.size(); i += 2) {
        auto hexVal = [](char c) -> int {
            if (c >= '0' && c <= '9') return c - '0';
            if (c >= 'a' && c <= 'f') return 10 + (c - 'a');
            if (c >= 'A' && c <= 'F') return 10 + (c - 'A');
            return -1;
        };
        int h = hexVal(hex_str[i]);
        int l = hexVal(hex_str[i+1]);
        if (h == -1 || l == -1) throw std::invalid_argument("Invalid hex characters");
        bytes.push_back(static_cast<std::byte>((h << 4) | l));
    }
    
    auto block_res = core::Block::deserialize(bytes);
    if (!block_res.has_value()) {
        throw std::invalid_argument("Failed to deserialize block");
    }
    
    auto block = std::make_unique<core::Block>(std::move(block_res.value()));
    std::string block_hash = core::crypto::hashToHex(block->hash());
    
    if (auto res = chain.addBlock(std::move(block)); !res) {
        throw std::runtime_error("Failed to add block: " + std::string(res.error().message()));
    }
    
    return block_hash;
}

json RpcServer::Impl::getmnemonic(const json&) {
    if (!wallet_manager || !wallet_manager->getWallet()) {
        throw std::runtime_error("Wallet is not loaded");
    }
    std::string mnemonic = wallet_manager->getWallet()->getMnemonic();
    if (mnemonic.empty()) {
        throw std::runtime_error("Wallet has no mnemonic (might be old JBOK wallet)");
    }
    json result;
    result["mnemonic"] = mnemonic;
    return result;
}

json RpcServer::Impl::importmnemonic(const json& params) {
    if (!wallet_manager || !wallet_manager->getWallet()) {
        throw std::runtime_error("Wallet is not loaded");
    }
    if (params.empty()) {
        throw std::invalid_argument("Expected mnemonic string");
    }
    std::string mnemonic = params[0].get<std::string>();
    auto res = wallet_manager->getWallet()->initializeFromMnemonic(mnemonic);
    if (!res) {
        throw std::runtime_error("Failed to import mnemonic: " + std::string(res.error().message()));
    }
    
    saveWalletToActiveDataDir(*wallet_manager->getWallet(), "importmnemonic RPC");
    
    return true;
}

} // namespace blockchain::rpc
