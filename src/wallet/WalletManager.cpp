#include "blockcore/wallet/WalletManager.hpp"
#include "blockcore/core/Crypto.hpp"
#include "blockcore/core/Transaction.hpp"
#include "blockcore/core/Script.hpp"
#include "blockcore/util/Logger.hpp"

#include <algorithm>

namespace blockchain::wallet {

namespace {

void pushScriptData(ByteVec& script, ByteSpan data) {
    const std::size_t len = data.size();
    if (len <= 0x4B) {
        script.push_back(static_cast<std::byte>(len));
    } else if (len <= 0xFF) {
        script.push_back(std::byte{0x4C}); // OP_PUSHDATA1
        script.push_back(static_cast<std::byte>(len));
    } else {
        script.push_back(std::byte{0x4D}); // OP_PUSHDATA2 (16-bit LE)
        script.push_back(static_cast<std::byte>(len & 0xFF));
        script.push_back(static_cast<std::byte>((len >> 8) & 0xFF));
    }
    script.insert(script.end(), data.begin(), data.end());
}

} // namespace

WalletManager::WalletManager(std::shared_ptr<Wallet> wallet, core::Chain& chain)
    : wallet_(std::move(wallet)), chain_(chain) {

    // Initial sync with existing chain state
    syncFromChain();

    // Subscribe to new blocks
    chain_.onBlockAccepted([this](const core::SharedBlock& block, BlockHeight height) {
        this->onBlockAccepted(block, height);
    });
}

void WalletManager::syncFromChain() const {
    if (!wallet_) return;
    auto wallet_addresses = wallet_->getAddresses();

    // Query Chain outside WalletManager::mutex_ to preserve strict Chain -> WalletManager lock order
    std::unordered_map<core::TxOutPoint, core::TxOutput, core::TxOutPointHash> chain_utxos;
    for (const auto& addr : wallet_addresses) {
        auto addr_utxos = chain_.getUtxosByAddress(addr);
        for (const auto& [outpoint, entry] : addr_utxos) {
            chain_utxos.emplace(outpoint, entry.output);
        }
    }

    std::lock_guard<std::mutex> lock(mutex_);
    for (auto it = pending_spent_utxos_.begin(); it != pending_spent_utxos_.end(); ) {
        if (!chain_utxos.contains(*it)) {
            it = pending_spent_utxos_.erase(it);
        } else {
            ++it;
        }
    }

    utxos_.clear();
    for (auto& [outpoint, output] : chain_utxos) {
        if (!pending_spent_utxos_.contains(outpoint)) {
            utxos_.emplace(outpoint, std::move(output));
        }
    }
}

auto WalletManager::getBalance() const -> Amount {
    syncFromChain();
    std::lock_guard<std::mutex> lock(mutex_);
    Amount total = 0;
    for (const auto& [outpoint, utxo] : utxos_) {
        total += utxo.value;
    }
    return total;
}

auto WalletManager::createTransaction(const core::Address& to_address, 
                                      Amount amount, 
                                      Amount fee) -> Result<std::unique_ptr<core::Transaction>> {
    syncFromChain();
    std::lock_guard<std::mutex> lock(mutex_);

    Amount target_amount = amount + fee;
    Amount collected_amount = 0;

    std::vector<core::TxOutPoint> selected_utxos;

    // Very simple UTXO selection (greedy)
    for (const auto& [outpoint, utxo] : utxos_) {
        selected_utxos.push_back(outpoint);
        collected_amount += utxo.value;

        if (collected_amount >= target_amount) {
            break;
        }
    }

    if (collected_amount < target_amount) {
        return makeError(ErrorCode::kInsufficientFunds, "Insufficient funds in wallet");
    }

    std::vector<core::TxInput> inputs;
    // Create inputs
    for (const auto& outpoint : selected_utxos) {
        core::TxInput input{};
        input.prev_output = outpoint;
        // Signature will be applied later
        inputs.push_back(std::move(input));
    }

    std::vector<core::TxOutput> outputs;
    // Create primary output
    core::TxOutput primary_out{};
    primary_out.value = amount;
    // Create P2PKH pubkey_script
    const auto& to_hash = to_address.getHash();
    primary_out.pubkey_script.push_back(std::byte{0x76}); // OP_DUP
    primary_out.pubkey_script.push_back(std::byte{0xA9}); // OP_HASH160
    primary_out.pubkey_script.push_back(std::byte{0x14}); // Push 20 bytes
    primary_out.pubkey_script.insert(primary_out.pubkey_script.end(), to_hash.begin(), to_hash.end());
    primary_out.pubkey_script.push_back(std::byte{0x88}); // OP_EQUALVERIFY
    primary_out.pubkey_script.push_back(std::byte{0xAC}); // OP_CHECKSIG
    outputs.push_back(std::move(primary_out));

    // Create change output if needed
    if (collected_amount > target_amount) {
        // Need a change address - generate one or use existing
        auto addrs = wallet_->getAddresses();
        if (addrs.empty()) {
            return makeError(ErrorCode::kNotFound, "No addresses in wallet for change");
        }
        
        core::TxOutput change_out{};
        change_out.value = collected_amount - target_amount;
        
        const auto& change_hash = addrs[0].getHash();
        change_out.pubkey_script.push_back(std::byte{0x76}); // OP_DUP
        change_out.pubkey_script.push_back(std::byte{0xA9}); // OP_HASH160
        change_out.pubkey_script.push_back(std::byte{0x14}); // Push 20 bytes
        change_out.pubkey_script.insert(change_out.pubkey_script.end(), change_hash.begin(), change_hash.end());
        change_out.pubkey_script.push_back(std::byte{0x88}); // OP_EQUALVERIFY
        change_out.pubkey_script.push_back(std::byte{0xAC}); // OP_CHECKSIG
        outputs.push_back(std::move(change_out));
    }

    // Sign inputs
    // In a real system, we'd hash the transaction (SIGHASH_ALL) and sign that hash.
    // Here we'll do a basic hash of the TxOutPoint data to prove ownership for now, 
    // or just leave it empty if we haven't implemented full tx hashing yet.
    // TODO: Implement full tx hashing in Transaction.
    for (std::size_t i = 0; i < selected_utxos.size(); ++i) {
        const auto& outpoint = selected_utxos[i];
        const auto& utxo = utxos_[outpoint];
        
        // Find which address owns this UTXO
        core::Address owner_addr;
        bool found_owner = false;
        
        for (const auto& addr : wallet_->getAddresses()) {
            const auto& hash = addr.getHash();
            
            bool is_p2pkh = utxo.pubkey_script.size() == 25 &&
                            utxo.pubkey_script[0] == std::byte{0x76} &&
                            utxo.pubkey_script[1] == std::byte{0xA9} &&
                            utxo.pubkey_script[2] == std::byte{0x14} &&
                            utxo.pubkey_script[23] == std::byte{0x88} &&
                            utxo.pubkey_script[24] == std::byte{0xAC};
            
            if (is_p2pkh && std::equal(hash.begin(), hash.end(), utxo.pubkey_script.begin() + 3)) {
                owner_addr = addr;
                found_owner = true;
                break;
            } else if (utxo.pubkey_script.size() == hash.size() &&
                       std::equal(utxo.pubkey_script.begin(), utxo.pubkey_script.end(), hash.begin())) {
                // Fallback for old simple hash format
                owner_addr = addr;
                found_owner = true;
                break;
            }
        }

        if (!found_owner) {
            return makeError(ErrorCode::kSigningFailed, "Could not find owner key for UTXO");
        }

        // Compute correct signature hash using ScriptInterpreter
        core::Transaction temp_tx(inputs, outputs);
        Hash256 sighash = core::ScriptInterpreter::computeSignatureHash(temp_tx, i, utxo.pubkey_script, utxo.value);
        
        auto sig_res = wallet_->sign(owner_addr, sighash);
        if (!sig_res) {
            return makeError(sig_res.error().code(), "Failed to sign transaction input");
        }

        auto pub_key_res = wallet_->getPublicKey(owner_addr);
        if (!pub_key_res) {
            return makeError(pub_key_res.error().code(), "Failed to retrieve public key");
        }

        // ScriptSig: [Push length] [Signature] [Push length] [PublicKey]
        auto& script = inputs[i].signature_script;
        pushScriptData(script, sig_res.value());
        pushScriptData(script, pub_key_res.value());
    }

    auto tx = std::make_unique<core::Transaction>(std::move(inputs), std::move(outputs));

    // Remove used UTXOs from wallet's active set immediately (optimistic update)
    for (const auto& outpoint : selected_utxos) {
        utxos_.erase(outpoint);
        pending_spent_utxos_.insert(outpoint);
    }

    return tx;
}

void WalletManager::revertPendingSpend(std::span<const core::TxOutPoint> outpoints) {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        for (const auto& outpoint : outpoints) {
            pending_spent_utxos_.erase(outpoint);
        }
    }
    syncFromChain();
}

void WalletManager::onBlockAccepted(const core::SharedBlock& block, BlockHeight height) {
    (void)height;
    std::lock_guard<std::mutex> lock(mutex_);

    auto wallet_addresses = wallet_->getAddresses();
    if (wallet_addresses.empty()) return;

    for (const auto& tx : block->transactions()) {
        // 1. Remove spent UTXOs
        for (const auto& input : tx.inputs()) {
            utxos_.erase(input.prev_output);
            pending_spent_utxos_.erase(input.prev_output);
        }

        // 2. Add received UTXOs
        OutputIndex index = 0;
        for (const auto& output : tx.outputs()) {
            // Check if this output belongs to us
            // Currently matching the pubkey_script directly against the address hash
            for (const auto& addr : wallet_addresses) {
                const auto& hash = addr.getHash();
                
                // Check if it's a P2PKH script for this address
                // OP_DUP (0x76) OP_HASH160 (0xA9) PUSH_20 (0x14) <hash> OP_EQUALVERIFY (0x88) OP_CHECKSIG (0xAC)
                bool is_p2pkh = output.pubkey_script.size() == 25 &&
                                output.pubkey_script[0] == std::byte{0x76} &&
                                output.pubkey_script[1] == std::byte{0xA9} &&
                                output.pubkey_script[2] == std::byte{0x14} &&
                                output.pubkey_script[23] == std::byte{0x88} &&
                                output.pubkey_script[24] == std::byte{0xAC};
                
                if (is_p2pkh) {
                    bool hash_matches = std::equal(hash.begin(), hash.end(), output.pubkey_script.begin() + 3);
                    if (hash_matches) {
                        core::TxOutPoint outpoint{tx.hash(), index};
                        utxos_[outpoint] = output;
                        LOG_INFO("Wallet received " + std::to_string(output.value) + " satoshis");
                        break;
                    }
                }
            }
            index++;
        }
    }
}

auto WalletManager::createRingCtTransaction(const core::Address& to_address, 
                                            Amount amount, 
                                            Amount fee,
                                            size_t ring_size) -> Result<std::unique_ptr<core::Transaction>> {
    syncFromChain();
    std::lock_guard<std::mutex> lock(mutex_);

    Amount target_amount = amount + fee;
    Amount collected_amount = 0;
    std::vector<core::TxOutPoint> selected_utxos;

    for (const auto& [outpoint, utxo] : utxos_) {
        selected_utxos.push_back(outpoint);
        collected_amount += utxo.value;
        if (collected_amount >= target_amount) break;
    }

    if (collected_amount < target_amount) {
        return makeError(ErrorCode::kInsufficientFunds, "Insufficient funds for RingCT tx");
    }

    std::vector<core::TxInput> inputs;
    for (std::size_t i = 0; i < selected_utxos.size(); ++i) {
        const auto& outpoint = selected_utxos[i];
        const auto& utxo = utxos_[outpoint];

        core::TxInput input{};
        input.prev_output = outpoint; 
        
        core::Address owner_addr;
        bool found_owner = false;
        for (const auto& addr : wallet_->getAddresses()) {
            const auto& hash = addr.getHash();
            bool is_p2pkh = utxo.pubkey_script.size() == 25 &&
                            utxo.pubkey_script[0] == std::byte{0x76} &&
                            utxo.pubkey_script[1] == std::byte{0xA9} &&
                            utxo.pubkey_script[2] == std::byte{0x14} &&
                            utxo.pubkey_script[23] == std::byte{0x88} &&
                            utxo.pubkey_script[24] == std::byte{0xAC};
            if (is_p2pkh && std::equal(hash.begin(), hash.end(), utxo.pubkey_script.begin() + 3)) {
                owner_addr = addr;
                found_owner = true;
                break;
            } else if (utxo.pubkey_script.size() == hash.size() &&
                       std::equal(utxo.pubkey_script.begin(), utxo.pubkey_script.end(), hash.begin())) {
                owner_addr = addr;
                found_owner = true;
                break;
            }
        }
        if (!found_owner) return makeError(ErrorCode::kSigningFailed, "Owner not found");

        auto decoys = chain_.getRandomUtxos(ring_size - 1);
        std::vector<core::TxOutPoint> ring_outpoints = decoys;
        ring_outpoints.push_back(outpoint); 
        
        input.ring_outputs = ring_outpoints;
        
        auto ki_res = wallet_->generateKeyImage(owner_addr);
        if (!ki_res) {
            return makeError(ki_res.error().code(), "Failed to generate Key Image");
        }
        input.key_image = ki_res.value();
        
        inputs.push_back(std::move(input));
    }

    std::vector<core::TxOutput> outputs;
    
    core::TxOutput primary_out{};
    primary_out.value = amount;
    
    const auto& to_hash = to_address.getHash();
    primary_out.pubkey_script.push_back(std::byte{0x76});
    primary_out.pubkey_script.push_back(std::byte{0xA9});
    primary_out.pubkey_script.push_back(std::byte{0x14});
    primary_out.pubkey_script.insert(primary_out.pubkey_script.end(), to_hash.begin(), to_hash.end());
    primary_out.pubkey_script.push_back(std::byte{0x88});
    primary_out.pubkey_script.push_back(std::byte{0xAC});
    
    auto pc_res = core::crypto::createPedersenCommitment(amount, ByteVec(32, std::byte{0x01})); 
    if (pc_res) primary_out.commitment = pc_res.value();
    
    auto rp_res = core::crypto::generateRangeProof(amount, ByteVec(32, std::byte{0x01}));
    if (rp_res) primary_out.range_proof = rp_res.value();
    
    outputs.push_back(std::move(primary_out));

    if (collected_amount > target_amount) {
        auto addrs = wallet_->getAddresses();
        if (addrs.empty()) return makeError(ErrorCode::kNotFound, "No change address");
        
        core::TxOutput change_out{};
        change_out.value = collected_amount - target_amount;
        
        const auto& change_hash = addrs[0].getHash();
        change_out.pubkey_script.push_back(std::byte{0x76});
        change_out.pubkey_script.push_back(std::byte{0xA9});
        change_out.pubkey_script.push_back(std::byte{0x14});
        change_out.pubkey_script.insert(change_out.pubkey_script.end(), change_hash.begin(), change_hash.end());
        change_out.pubkey_script.push_back(std::byte{0x88});
        change_out.pubkey_script.push_back(std::byte{0xAC});
        
        auto change_pc = core::crypto::createPedersenCommitment(change_out.value, ByteVec(32, std::byte{0x02}));
        if (change_pc) change_out.commitment = change_pc.value();
        
        auto change_rp = core::crypto::generateRangeProof(change_out.value, ByteVec(32, std::byte{0x02}));
        if (change_rp) change_out.range_proof = change_rp.value();
        
        outputs.push_back(std::move(change_out));
    }

    auto tx = std::make_unique<core::Transaction>(std::move(inputs), std::move(outputs), 3); 

    for (const auto& outpoint : selected_utxos) {
        utxos_.erase(outpoint);
        pending_spent_utxos_.insert(outpoint);
    }

    return tx;
}

} // namespace blockchain::wallet
