#include <iostream>
#include <string>
#include <vector>
#include <httplib.h>
#include <nlohmann/json.hpp>
#include <CLI/CLI.hpp>
#include "blockcore/wallet/Wallet.hpp"
#include "blockcore/core/Crypto.hpp"
#include "blockcore/core/Transaction.hpp"
#include "blockcore/core/Address.hpp"
#include "blockcore/util/Logger.hpp"
#include "blockcore/util/Config.hpp"
#include "blockcore/core/NetworkParams.hpp"
#include <filesystem>

using json = nlohmann::json;

json rpc_call(const std::string& method, const json& params = json::array()) {
    auto& config = blockchain::util::Config::instance();
    bool is_testnet = config.getBool("testnet", false);
    if (is_testnet) {
        blockchain::core::NetworkParams::setActiveNetwork(blockchain::core::NetworkType::kTestnet);
    }
    std::string host = config.getString("rpchost", "127.0.0.1");
    int port = config.getInt("rpcport", blockchain::core::NetworkParams::active().defaultRpcPort());
    std::string rpcuser = config.getString("rpcuser");
    std::string rpcpassword = config.getString("rpcpassword");

    httplib::Client cli(host, port);
    
    if (!rpcuser.empty() && !rpcpassword.empty()) {
        cli.set_basic_auth(rpcuser.c_str(), rpcpassword.c_str());
    }

    json payload = {
        {"jsonrpc", "2.0"},
        {"id", 1},
        {"method", method},
        {"params", params}
    };
    
    auto res = cli.Post("/", payload.dump(), "application/json");
    if (!res) {
        throw std::runtime_error("RPC connection failed");
    }
    if (res->status != 200) {
        throw std::runtime_error("RPC returned HTTP error " + std::to_string(res->status));
    }
    
    json response = json::parse(res->body);
    if (response.contains("error") && !response["error"].is_null()) {
        throw std::runtime_error("RPC Error: " + response["error"]["message"].get<std::string>());
    }
    return response["result"];
}

int main(int argc, char** argv) {
    CLI::App app{"BlockCore CLI Wallet"};

    std::string datadir = "./data";
    std::string conf_file = "";
    bool is_testnet = false;
    app.add_option("-d,--datadir", datadir, "Data directory");
    app.add_option("-c,--conf", conf_file, "Path to blockcore.conf");
    app.add_flag("--testnet", is_testnet, "Run on the test network");

    auto info_cmd = app.add_subcommand("info", "Get blockchain info");
    auto getnewaddress_cmd = app.add_subcommand("getnewaddress", "Generate a new wallet address");
    std::string address_type = "legacy";
    getnewaddress_cmd->add_option("--type", address_type, "Address type (legacy|pqc)");
    auto balance_cmd = app.add_subcommand("balance", "Get wallet balance");
    auto send_cmd = app.add_subcommand("send", "Send BXC to an address");

    std::string to_address;
    uint64_t amount = 0;
    send_cmd->add_option("address", to_address, "Recipient address")->required();
    send_cmd->add_option("amount", amount, "Amount in BXC (satoshis)")->required();

    app.require_subcommand(1);

    CLI11_PARSE(app, argc, argv);

    auto& config = blockchain::util::Config::instance();
    std::filesystem::path conf_path = conf_file.empty() ? std::filesystem::path(datadir) / "blockcore.conf" : std::filesystem::path(conf_file);
    if (std::filesystem::exists(conf_path)) {
        config.load(conf_path);
    }
    
    if (app.count("--testnet")) {
        config.setOverride("testnet", "1");
        blockchain::core::NetworkParams::setActiveNetwork(blockchain::core::NetworkType::kTestnet);
    }

    try {
        if (*info_cmd) {
            json result = rpc_call("getblockchaininfo");
            std::cout << result.dump(4) << std::endl;
        } else if (*getnewaddress_cmd) {
            blockchain::wallet::Wallet wallet;
            if (!wallet.load("wallet.dat")) {
                if (!wallet.initializeNew()) {
                    std::cerr << "Failed to initialize new wallet" << std::endl;
                    return 1;
                }
            }
            
            blockchain::core::AddressType type_enum = blockchain::core::AddressType::LEGACY;
            if (address_type == "pqc") {
                type_enum = blockchain::core::AddressType::PQC;
            } else if (address_type != "legacy") {
                std::cerr << "Invalid address type: " << address_type << std::endl;
                return 1;
            }
            
            auto addr = wallet.generateNewAddress(type_enum).value();
            if (!wallet.save("wallet.dat")) {
                std::cerr << "Failed to save wallet" << std::endl;
                return 1;
            }
            std::cout << addr.toString() << std::endl;
        } else if (*balance_cmd) {
            blockchain::wallet::Wallet wallet;
            if (!wallet.load("wallet.dat")) {
                std::cout << "Balance: 0 satoshis (wallet.dat not found)" << std::endl;
                return 0;
            }
            uint64_t total_balance = 0;
            
            auto addresses = wallet.getAddresses();
            for (const auto& addr : addresses) {
                json params = json::array();
                params.push_back(addr.toString());
                json utxos = rpc_call("listunspent", params);
                for (const auto& u : utxos) {
                    total_balance += static_cast<uint64_t>(u["amount"].get<int64_t>());
                }
            }
            std::cout << "Balance: " << total_balance << " satoshis" << std::endl;
        } else if (*send_cmd) {
            blockchain::wallet::Wallet wallet;
            if (!wallet.load("wallet.dat")) {
                throw std::runtime_error("Wallet not found");
            }
            
            // 1. Fetch UTXOs from node
            std::vector<std::pair<blockchain::core::TxOutPoint, blockchain::core::UtxoEntry>> all_utxos;
            auto addresses = wallet.getAddresses();
            
            for (const auto& addr : addresses) {
                json params = json::array();
                params.push_back(addr.toString());
                json utxos = rpc_call("listunspent", params);
                
                for (const auto& u : utxos) {
                    blockchain::core::TxOutPoint outpoint;
                    
                    std::string hex_str = u["txid"].get<std::string>();
                    blockchain::ByteVec hash_bytes;
                    for (size_t i = 0; i < hex_str.size(); i += 2) {
                        auto hexVal = [](char c) -> int {
                            if (c >= '0' && c <= '9') return c - '0';
                            if (c >= 'a' && c <= 'f') return 10 + (c - 'a');
                            if (c >= 'A' && c <= 'F') return 10 + (c - 'A');
                            return -1;
                        };
                        int h = hexVal(hex_str[i]);
                        int l = hexVal(hex_str[i+1]);
                        hash_bytes.push_back(static_cast<std::byte>((h << 4) | l));
                    }
                    std::copy(hash_bytes.begin(), hash_bytes.end(), outpoint.tx_hash.begin());
                    outpoint.output_index = u["vout"].get<uint32_t>();
                    
                    blockchain::core::UtxoEntry entry;
                    entry.output.value = static_cast<blockchain::Amount>(u["amount"].get<int64_t>());
                    
                    // Construct pubkey_script
                    const auto& to_hash = addr.getHash();
                    entry.output.pubkey_script.push_back(std::byte{0x76});
                    entry.output.pubkey_script.push_back(std::byte{0xA9});
                    entry.output.pubkey_script.push_back(std::byte{0x14});
                    entry.output.pubkey_script.insert(entry.output.pubkey_script.end(), to_hash.begin(), to_hash.end());
                    entry.output.pubkey_script.push_back(std::byte{0x88});
                    entry.output.pubkey_script.push_back(std::byte{0xAC});
                    
                    all_utxos.push_back({outpoint, entry});
                }
            }
            
            // 2. Select UTXOs
            uint64_t selected_value = 0;
            std::vector<blockchain::core::TxInput> inputs;
            
            for (const auto& [outpoint, entry] : all_utxos) {
                if (selected_value >= amount) break;
                blockchain::core::TxInput input;
                input.prev_output = outpoint;
                inputs.push_back(input);
                selected_value += static_cast<uint64_t>(entry.output.value);
            }
            
            if (selected_value < amount) {
                throw std::runtime_error("Insufficient funds");
            }
            
            // 3. Create Outputs
            std::vector<blockchain::core::TxOutput> outputs;
            blockchain::core::TxOutput primary_out;
            primary_out.value = static_cast<blockchain::Amount>(amount);
            auto dest_addr = blockchain::core::Address::fromString(to_address).value();
            const auto& dest_hash = dest_addr.getHash();
            primary_out.pubkey_script.push_back(std::byte{0x76});
            primary_out.pubkey_script.push_back(std::byte{0xA9});
            primary_out.pubkey_script.push_back(std::byte{0x14});
            primary_out.pubkey_script.insert(primary_out.pubkey_script.end(), dest_hash.begin(), dest_hash.end());
            primary_out.pubkey_script.push_back(std::byte{0x88});
            primary_out.pubkey_script.push_back(std::byte{0xAC});
            outputs.push_back(primary_out);
            
            if (selected_value > amount) {
                blockchain::core::TxOutput change_out;
                change_out.value = static_cast<blockchain::Amount>(selected_value - amount);
                const auto& change_hash = addresses[0].getHash();
                change_out.pubkey_script.push_back(std::byte{0x76});
                change_out.pubkey_script.push_back(std::byte{0xA9});
                change_out.pubkey_script.push_back(std::byte{0x14});
                change_out.pubkey_script.insert(change_out.pubkey_script.end(), change_hash.begin(), change_hash.end());
                change_out.pubkey_script.push_back(std::byte{0x88});
                change_out.pubkey_script.push_back(std::byte{0xAC});
                outputs.push_back(change_out);
            }
            
            blockchain::core::Transaction tx(inputs, outputs, 1, 0);
            
            // 4. Sign inputs
            for (size_t i = 0; i < tx.inputs().size(); i++) {
                // Determine owner address from all_utxos
                blockchain::core::Address owner_addr;
                for (const auto& [outpoint, entry] : all_utxos) {
                    if (outpoint.tx_hash == tx.inputs()[i].prev_output.tx_hash && outpoint.output_index == tx.inputs()[i].prev_output.output_index) {
                        for (const auto& w_addr : addresses) {
                            if (std::equal(w_addr.getHash().begin(), w_addr.getHash().end(), entry.output.pubkey_script.begin() + 3)) {
                                owner_addr = w_addr;
                                break;
                            }
                        }
                    }
                }
                
                blockchain::Hash256 dummy_hash{};
                auto sig_res = wallet.sign(owner_addr, dummy_hash);
                auto pub_res = wallet.getPublicKey(owner_addr);
                
                // Need a const cast to modify inputs since we didn't keep a non-const ref to inputs
                // Actually, tx.inputs() returns a span of const TxInput. 
                // Wait, Transaction doesn't allow modifying inputs after creation? 
                // Let's modify the local vector first before creating Transaction!
            }
            
            // Fix: Modify inputs vector directly before creating Transaction
            for (size_t i = 0; i < inputs.size(); i++) {
                blockchain::core::Address owner_addr;
                for (const auto& [outpoint, entry] : all_utxos) {
                    if (outpoint.tx_hash == inputs[i].prev_output.tx_hash && outpoint.output_index == inputs[i].prev_output.output_index) {
                        for (const auto& w_addr : addresses) {
                            if (std::equal(w_addr.getHash().begin(), w_addr.getHash().end(), entry.output.pubkey_script.begin() + 3)) {
                                owner_addr = w_addr;
                                break;
                            }
                        }
                    }
                }
                
                blockchain::Hash256 dummy_hash{};
                auto sig_res = wallet.sign(owner_addr, dummy_hash);
                auto pub_res = wallet.getPublicKey(owner_addr);
                
                auto& script = inputs[i].signature_script;
                script.insert(script.end(), sig_res.value().begin(), sig_res.value().end());
                script.insert(script.end(), pub_res.value().begin(), pub_res.value().end());
            }
            
            // Now create Transaction
            blockchain::core::Transaction signed_tx(inputs, outputs, 1, 0);
            
            // 5. Serialize and Broadcast
            blockchain::ByteVec buffer;
            signed_tx.serialize(buffer);
            std::string hex_str;
            for (auto b : buffer) {
                char buf[3];
                snprintf(buf, sizeof(buf), "%02x", static_cast<unsigned char>(b));
                hex_str += buf;
            }
            
            json send_params = json::array();
            send_params.push_back(hex_str);
            json txid = rpc_call("sendrawtransaction", send_params);
            std::cout << "Transaction broadcasted: " << txid.get<std::string>() << std::endl;
        }
    } catch (const std::exception& e) {
        std::cerr << "Error: " << e.what() << std::endl;
        return 1;
    }
    return 0;
}
