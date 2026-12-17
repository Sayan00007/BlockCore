#pragma once

// ==============================================================================
// BlockCore — Scripting Engine (Virtual Machine)
// ==============================================================================

#include "blockcore/core/Result.hpp"
#include "blockcore/core/Types.hpp"
#include "blockcore/core/Transaction.hpp"
#include "blockcore/core/Crypto.hpp"

#include <vector>
#include <span>
#include <cstdint>

namespace blockchain::core {

enum class Opcode : uint8_t {
    // Data push operations (0x01..0x4B = push length bytes directly)
    OP_PUSHDATA1    = 0x4C,
    OP_PUSHDATA2    = 0x4D,
    OP_PUSHDATA4    = 0x4E,

    // Execution opcodes:
    OP_DUP          = 0x76,
    OP_EQUAL        = 0x87,
    OP_EQUALVERIFY  = 0x88,
    OP_HASH160      = 0xA9,
    OP_CHECKSIG     = 0xAC,
    OP_RETURN       = 0x6A,
    
    // WASM Smart Contract Opcodes
    OP_DEPLOY_WASM  = 0xD0,
    OP_CALL_WASM    = 0xD1
};

class ScriptInterpreter {
public:
    /// Evaluates the combined signature_script and pubkey_script.
    /// @param sig_script The input unlocking script.
    /// @param pubkey_script The output locking script.
    /// @param tx The transaction containing the input.
    /// @param input_index The index of the input being validated (for signature hashing context).
    /// @param spent_output_value The amount of the UTXO being spent.
    /// @return Success if the script evaluates to true (stack top is non-zero).
    [[nodiscard]] static auto evaluate(
        const ByteVec& sig_script,
        const ByteVec& pubkey_script,
        const Transaction& tx,
        size_t input_index,
        Amount spent_output_value) -> VoidResult;

    [[nodiscard]] static auto computeSignatureHash(
        const Transaction& tx,
        size_t input_index,
        const ByteVec& pubkey_script,
        Amount spent_output_value) -> Hash256;

private:
    [[nodiscard]] static auto executeScript(
        const ByteVec& script,
        std::vector<ByteVec>& stack,
        const Transaction& tx,
        size_t input_index,
        Amount spent_output_value) -> VoidResult;
};

} // namespace blockchain::core
