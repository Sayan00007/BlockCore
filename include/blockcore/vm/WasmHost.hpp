#pragma once

#include "blockcore/core/Types.hpp"
#include "blockcore/core/Transaction.hpp"
#include <vector>
#include <memory>
#include <string>

// Forward declaration for Wasm3 structures
struct M3Environment;
struct M3Runtime;
struct M3Module;
typedef struct M3Environment *IM3Environment;
typedef struct M3Runtime *IM3Runtime;
typedef struct M3Module *IM3Module;

namespace blockchain::vm {

class WasmHost {
public:
    WasmHost();
    ~WasmHost();

    // Prevent copying
    WasmHost(const WasmHost&) = delete;
    WasmHost& operator=(const WasmHost&) = delete;

    /// Initialize the VM with a WebAssembly binary
    bool loadModule(const ByteVec& wasm_code);

    /// Execute the 'execute' function exported by the smart contract
    /// The contract must export a function `execute()`
    bool executeContract(const core::Transaction& tx);

private:
    IM3Environment env_{nullptr};
    IM3Runtime runtime_{nullptr};
    IM3Module module_{nullptr};

    // Link host APIs
    void linkHostApi();
};

} // namespace blockchain::vm
