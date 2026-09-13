#pragma once

#include "blockcore/core/Chain.hpp"
#include "blockcore/core/Transaction.hpp"
#include "blockcore/core/Mempool.hpp"
#include "blockcore/wallet/WalletManager.hpp"
#include "blockcore/net/INetworkProtocol.hpp"
#include "blockcore/util/ThreadPool.hpp"

#include <memory>
#include <string>
#include <cstdint>

namespace blockchain::rpc {

class RpcServer {
public:
    /// Constructs the RPC Server with required dependencies
    RpcServer(core::Chain& chain,
              core::Mempool& mempool,
              std::shared_ptr<wallet::WalletManager> wallet_manager,
              net::INetworkProtocol* network,
              util::ThreadPool& thread_pool);

    ~RpcServer();

    // Non-copyable, non-movable
    RpcServer(const RpcServer&) = delete;
    RpcServer& operator=(const RpcServer&) = delete;
    RpcServer(RpcServer&&) = delete;
    RpcServer& operator=(RpcServer&&) = delete;

    /// Starts the RPC server on the given port (non-blocking)
    void start(std::uint16_t port = 8332);

    /// Stops the RPC server gracefully
    void stop();

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace blockchain::rpc
