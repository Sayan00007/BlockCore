#include "blockcore/vm/WasmHost.hpp"

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wpedantic"
#pragma GCC diagnostic ignored "-Wold-style-cast"
#pragma GCC diagnostic ignored "-Wunused-parameter"
#pragma GCC diagnostic ignored "-Wconversion"

#include <wasm3.h>
#include <m3_env.h>

#pragma GCC diagnostic pop

#include <iostream>

namespace blockchain::vm {

WasmHost::WasmHost() {
    env_ = m3_NewEnvironment();
    if (!env_) {
        throw std::runtime_error("Failed to create WASM environment");
    }
    
    // Create runtime with 64KB stack (can be adjusted)
    runtime_ = m3_NewRuntime(env_, 64 * 1024, nullptr);
    if (!runtime_) {
        throw std::runtime_error("Failed to create WASM runtime");
    }
}

WasmHost::~WasmHost() {
    if (runtime_) m3_FreeRuntime(runtime_);
    if (env_) m3_FreeEnvironment(env_);
}

bool WasmHost::loadModule(const ByteVec& wasm_code) {
    if (wasm_code.empty()) return false;
    
    M3Result result = m3_ParseModule(env_, &module_, reinterpret_cast<const uint8_t*>(wasm_code.data()), static_cast<uint32_t>(wasm_code.size()));
    if (result) {
        std::cerr << "WASM Parse Error: " << result << std::endl;
        return false;
    }
    
    result = m3_LoadModule(runtime_, module_);
    if (result) {
        std::cerr << "WASM Load Error: " << result << std::endl;
        return false;
    }
    
    linkHostApi();
    return true;
}

// Dummy host API function to inject into WASM
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wpedantic"
#pragma GCC diagnostic ignored "-Wold-style-cast"
#pragma GCC diagnostic ignored "-Wunused-parameter"
#pragma GCC diagnostic ignored "-Wconversion"
m3ApiRawFunction(m3_blockcore_log) {
    m3ApiGetArgMem(const char*, msg);
    std::cout << "[WASM Log]: " << msg << std::endl;
    m3ApiSuccess();
}
#pragma GCC diagnostic pop

void WasmHost::linkHostApi() {
    // Link a basic logging function to the module
    m3_LinkRawFunction(module_, "env", "log", "v(i)", &m3_blockcore_log);
}

bool WasmHost::executeContract(const core::Transaction& /*tx*/) {
    if (!runtime_ || !module_) return false;
    
    IM3Function func;
    M3Result result = m3_FindFunction(&func, runtime_, "execute");
    if (result) {
        std::cerr << "WASM Execution Error: Function 'execute' not found. " << result << std::endl;
        return false;
    }
    
    // Call 'execute' with no arguments for now
    result = m3_CallV(func);
    if (result) {
        std::cerr << "WASM Execution Error: " << result << std::endl;
        return false;
    }
    
    return true;
}

} // namespace blockchain::vm
