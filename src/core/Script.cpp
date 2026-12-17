#include "blockcore/core/Script.hpp"
#include "blockcore/vm/WasmHost.hpp"
#include <openssl/ripemd.h>
#include <openssl/sha.h>
#include <algorithm>
#include <cstring>
#include <stdexcept>

// OpenSSL 3.0 deprecates low-level digest APIs like RIPEMD160, but they are still heavily used in crypto
#if defined(__GNUC__) || defined(__clang__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wdeprecated-declarations"
#elif defined(_MSC_VER)
#pragma warning(push)
#pragma warning(disable: 4996)
#endif

namespace blockchain::core {

[[nodiscard]] static auto hash160(ByteSpan data) -> ByteVec {
    Hash256 full_hash = crypto::doubleSha256(data);
    ByteVec pkh(20);
    std::memcpy(pkh.data(), full_hash.data(), 20);
    return pkh;
}

[[nodiscard]] static auto bytesToHexPrefix(ByteSpan data, size_t max_bytes = 20) -> std::string {
    static constexpr char kHex[] = "0123456789abcdef";
    const size_t limit = (std::min)(data.size(), max_bytes);
    std::string out;
    out.reserve(limit * 2 + 3);
    for (size_t i = 0; i < limit; ++i) {
        const auto v = static_cast<uint8_t>(data[i]);
        out.push_back(kHex[(v >> 4) & 0x0F]);
        out.push_back(kHex[v & 0x0F]);
    }
    if (data.size() > max_bytes) {
        out += "...";
    }
    return out;
}

#if defined(__GNUC__) || defined(__clang__)
#pragma GCC diagnostic pop
#elif defined(_MSC_VER)
#pragma warning(pop)
#endif

auto ScriptInterpreter::evaluate(
    const ByteVec& sig_script,
    const ByteVec& pubkey_script,
    const Transaction& tx,
    size_t input_index,
    Amount spent_output_value) -> VoidResult 
{
    std::vector<ByteVec> stack;

    // 1. Execute signature script
    if (auto res = executeScript(sig_script, stack, tx, input_index, spent_output_value); !res) {
        return res;
    }

    // 2. Execute pubkey script
    if (auto res = executeScript(pubkey_script, stack, tx, input_index, spent_output_value); !res) {
        return res;
    }

    // 3. Verify top of stack is non-zero (true)
    if (stack.empty()) {
        return makeError(ErrorCode::kInvalidSignature, "Script failed: empty stack at the end");
    }

    const auto& top = stack.back();
    bool is_true = false;
    for (auto b : top) {
        if (b != std::byte{0}) {
            is_true = true;
            break;
        }
    }

    if (!is_true) {
        return makeError(ErrorCode::kInvalidSignature, "Script failed: evaluates to false");
    }

    return {};
}

auto ScriptInterpreter::executeScript(
    const ByteVec& script,
    std::vector<ByteVec>& stack,
    const Transaction& tx,
    size_t input_index,
    Amount spent_output_value) -> VoidResult 
{
    size_t pc = 0;
    while (pc < script.size()) {
        uint8_t opcode = static_cast<uint8_t>(script[pc++]);

        // Push data (0x01 - 0x4B direct, 0x4C OP_PUSHDATA1, 0x4D OP_PUSHDATA2)
        if ((opcode >= 0x01 && opcode <= 0x4B) ||
            opcode == static_cast<uint8_t>(Opcode::OP_PUSHDATA1) ||
            opcode == static_cast<uint8_t>(Opcode::OP_PUSHDATA2)) {
            size_t push_len = opcode;
            if (opcode == static_cast<uint8_t>(Opcode::OP_PUSHDATA1)) {
                if (pc + 1 > script.size()) {
                    return makeError(ErrorCode::kInvalidSignature, "Script error: OP_PUSHDATA1 missing length");
                }
                push_len = static_cast<uint8_t>(script[pc++]);
            } else if (opcode == static_cast<uint8_t>(Opcode::OP_PUSHDATA2)) {
                if (pc + 2 > script.size()) {
                    return makeError(ErrorCode::kInvalidSignature, "Script error: OP_PUSHDATA2 missing length");
                }
                push_len = static_cast<size_t>(static_cast<uint8_t>(script[pc])) |
                           (static_cast<size_t>(static_cast<uint8_t>(script[pc + 1])) << 8);
                pc += 2;
            }
            if (pc + push_len > script.size()) {
                return makeError(ErrorCode::kInvalidSignature, "Script error: push data out of bounds");
            }
            ByteVec data(script.begin() + static_cast<std::ptrdiff_t>(pc), 
                         script.begin() + static_cast<std::ptrdiff_t>(pc + push_len));
            stack.push_back(std::move(data));
            pc += push_len;
        } 
        else if (opcode == static_cast<uint8_t>(Opcode::OP_DUP)) {
            if (stack.empty()) return makeError(ErrorCode::kInvalidSignature, "OP_DUP on empty stack");
            stack.push_back(stack.back());
        }
        else if (opcode == static_cast<uint8_t>(Opcode::OP_HASH160)) {
            if (stack.empty()) return makeError(ErrorCode::kInvalidSignature, "OP_HASH160 on empty stack");
            auto top = stack.back();
            stack.pop_back();
            stack.push_back(hash160(top));
        }
        else if (opcode == static_cast<uint8_t>(Opcode::OP_EQUAL) || opcode == static_cast<uint8_t>(Opcode::OP_EQUALVERIFY)) {
            if (stack.size() < 2) return makeError(ErrorCode::kInvalidSignature, "OP_EQUALVERIFY needs 2 items");
            auto a = stack.back(); stack.pop_back();
            auto b = stack.back(); stack.pop_back();
            
            bool equal = (a.size() == b.size());
            if (equal) {
                for (size_t i = 0; i < a.size(); ++i) {
                    if (a[i] != b[i]) {
                        equal = false;
                        break;
                    }
                }
            }

            if (opcode == static_cast<uint8_t>(Opcode::OP_EQUALVERIFY)) {
                if (!equal) {
                    return makeError(ErrorCode::kInvalidSignature,
                        "OP_EQUALVERIFY failed (got " + std::to_string(b.size()) +
                        "B [" + bytesToHexPrefix(b) + "], expected " + std::to_string(a.size()) +
                        "B [" + bytesToHexPrefix(a) + "])");
                }
            } else {
                ByteVec res_val(1, equal ? std::byte{1} : std::byte{0});
                stack.push_back(std::move(res_val));
            }
        }
        else if (opcode == static_cast<uint8_t>(Opcode::OP_CHECKSIG)) {
            if (stack.size() < 2) return makeError(ErrorCode::kInvalidSignature, "OP_CHECKSIG needs 2 items");
            auto pubkey = stack.back(); stack.pop_back();
            auto sig = stack.back(); stack.pop_back();

            Hash256 sighash = computeSignatureHash(tx, input_index, script, spent_output_value);
            
            bool valid = crypto::verifySignature(sighash, sig, pubkey);
            
            ByteVec res_val(1, valid ? std::byte{1} : std::byte{0});
            stack.push_back(std::move(res_val));
        }
        else if (opcode == static_cast<uint8_t>(Opcode::OP_RETURN)) {
            return makeError(ErrorCode::kInvalidSignature, "OP_RETURN executed");
        }
        else if (opcode == static_cast<uint8_t>(Opcode::OP_DEPLOY_WASM)) {
            // Deploy WASM: simply verifies it's a valid binary
            if (stack.empty()) return makeError(ErrorCode::kInvalidSignature, "OP_DEPLOY_WASM needs 1 item");
            auto wasm_bin = stack.back(); stack.pop_back();
            vm::WasmHost host;
            if (!host.loadModule(wasm_bin)) {
                return makeError(ErrorCode::kInvalidSignature, "Invalid WASM binary");
            }
            ByteVec res_val(1, std::byte{1});
            stack.push_back(std::move(res_val));
        }
        else if (opcode == static_cast<uint8_t>(Opcode::OP_CALL_WASM)) {
            if (stack.empty()) return makeError(ErrorCode::kInvalidSignature, "OP_CALL_WASM needs 1 item");
            auto wasm_bin = stack.back(); stack.pop_back();
            vm::WasmHost host;
            if (!host.loadModule(wasm_bin)) {
                return makeError(ErrorCode::kInvalidSignature, "Failed to load WASM binary");
            }
            if (!host.executeContract(tx)) {
                return makeError(ErrorCode::kInvalidSignature, "WASM contract execution failed");
            }
            ByteVec res_val(1, std::byte{1});
            stack.push_back(std::move(res_val));
        }
        else {
            return makeError(ErrorCode::kInvalidSignature, "Unknown or unsupported opcode: " + std::to_string(opcode));
        }
    }
    return {};
}

auto ScriptInterpreter::computeSignatureHash(
    const Transaction& tx,
    size_t input_index,
    const ByteVec& pubkey_script,
    Amount spent_output_value) -> Hash256 
{
    (void)spent_output_value; // Currently unused in simplified hash, but kept for interface completeness
    
    // Simplified signature hash (BIP143 style but basic for BlockCore)
    // We double-sha256 the transaction with the specific input's script set to the pubkey_script,
    // and other inputs' scripts set to empty. (This is standard pre-SegWit Bitcoin logic, simplified).
    
    // Instead of deep copy which is expensive, we serialize manually modifying the specific input
    ByteVec buffer;
    
    // Version
    uint32_t version = tx.version();
    buffer.insert(buffer.end(), reinterpret_cast<const std::byte*>(&version), reinterpret_cast<const std::byte*>(&version) + sizeof(version));
    
    // Input count (simplified 1 byte length since we usually have < 253 inputs in our tests)
    uint8_t input_count = static_cast<uint8_t>(tx.inputs().size());
    buffer.push_back(static_cast<std::byte>(input_count));
    
    for (size_t i = 0; i < tx.inputs().size(); ++i) {
        const auto& in = tx.inputs()[i];
        
        // Prevout (Hash 32 + Index 4 = 36 bytes)
        buffer.insert(buffer.end(), in.prev_output.tx_hash.begin(), in.prev_output.tx_hash.end());
        
        uint32_t index = in.prev_output.output_index;
        buffer.insert(buffer.end(), reinterpret_cast<const std::byte*>(&index), reinterpret_cast<const std::byte*>(&index) + sizeof(index));
        
        // Script
        if (i == input_index) {
            uint8_t script_len = static_cast<uint8_t>(pubkey_script.size());
            buffer.push_back(static_cast<std::byte>(script_len));
            buffer.insert(buffer.end(), pubkey_script.begin(), pubkey_script.end());
        } else {
            buffer.push_back(std::byte{0}); // Empty script
        }
        
        uint32_t sequence = in.sequence;
        buffer.insert(buffer.end(), reinterpret_cast<const std::byte*>(&sequence), reinterpret_cast<const std::byte*>(&sequence) + sizeof(sequence));
    }
    
    // Outputs
    uint8_t output_count = static_cast<uint8_t>(tx.outputs().size());
    buffer.push_back(static_cast<std::byte>(output_count));
    
    for (const auto& out : tx.outputs()) {
        uint64_t val = static_cast<uint64_t>(out.value);
        buffer.insert(buffer.end(), reinterpret_cast<const std::byte*>(&val), reinterpret_cast<const std::byte*>(&val) + sizeof(val));
        
        uint8_t script_len = static_cast<uint8_t>(out.pubkey_script.size());
        buffer.push_back(static_cast<std::byte>(script_len));
        buffer.insert(buffer.end(), out.pubkey_script.begin(), out.pubkey_script.end());
    }
    
    // Locktime
    uint64_t locktime = tx.lockTime();
    buffer.insert(buffer.end(), reinterpret_cast<const std::byte*>(&locktime), reinterpret_cast<const std::byte*>(&locktime) + sizeof(locktime));
    
    // Hash type (SIGHASH_ALL = 1)
    uint32_t hashtype = 1;
    buffer.insert(buffer.end(), reinterpret_cast<const std::byte*>(&hashtype), reinterpret_cast<const std::byte*>(&hashtype) + sizeof(hashtype));
    
    return crypto::doubleSha256(buffer);
}

} // namespace blockchain::core
