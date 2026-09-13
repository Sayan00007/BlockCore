#pragma once

// ==============================================================================
// BlockCore — NetworkParams
// Defines consensus parameters, magic bytes, and seed nodes for different networks.
// ==============================================================================

#include "blockcore/core/Types.hpp"
#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace blockchain::core {

enum class NetworkType {
    kMainnet,
    kTestnet,
    kRegtest
};

class NetworkParams {
public:
    // --- Accessors ---
    [[nodiscard]] auto networkType() const noexcept -> NetworkType { return type_; }
    [[nodiscard]] auto networkName() const noexcept -> std::string_view { return name_; }
    
    // --- P2P Networking ---
    [[nodiscard]] auto magicBytes() const noexcept -> const std::array<Byte, 4>& { return magic_; }
    [[nodiscard]] auto defaultPort() const noexcept -> std::uint16_t { return default_port_; }
    [[nodiscard]] auto defaultRpcPort() const noexcept -> std::uint16_t { return default_rpc_port_; }
    [[nodiscard]] auto seedNodes() const noexcept -> const std::vector<std::string>& { return seed_nodes_; }

    // --- Consensus Rules (Genesis) ---
    [[nodiscard]] auto genesisTimestamp() const noexcept -> Timestamp { return genesis_timestamp_; }
    [[nodiscard]] auto genesisTarget() const noexcept -> std::uint32_t { return genesis_target_; }
    [[nodiscard]] auto genesisNonce() const noexcept -> std::uint32_t { return genesis_nonce_; }
    [[nodiscard]] auto genesisMessage() const noexcept -> std::string_view { return genesis_message_; }
    [[nodiscard]] auto genesisReward() const noexcept -> Amount { return genesis_reward_; }

    // --- Singleton Factories ---
    [[nodiscard]] static const NetworkParams& mainnet() noexcept;
    [[nodiscard]] static const NetworkParams& testnet() noexcept;
    [[nodiscard]] static const NetworkParams& regtest() noexcept;

    // --- Active Network Management ---
    static void setActiveNetwork(NetworkType type) noexcept;
    [[nodiscard]] static const NetworkParams& active() noexcept;

private:
    NetworkType              type_;
    std::string              name_;
    std::array<Byte, 4>      magic_;
    std::uint16_t            default_port_;
    std::uint16_t            default_rpc_port_;
    std::vector<std::string> seed_nodes_;

    Timestamp                genesis_timestamp_;
    std::uint32_t            genesis_target_;
    std::uint32_t            genesis_nonce_;
    std::string              genesis_message_;
    Amount                   genesis_reward_;

    // Private constructor used by factories
    NetworkParams(NetworkType type, std::string name, std::array<Byte, 4> magic,
                  std::uint16_t p2p_port, std::uint16_t rpc_port, std::vector<std::string> seeds,
                  Timestamp gen_time, std::uint32_t gen_target, std::uint32_t gen_nonce,
                  std::string gen_message, Amount gen_reward);

    static NetworkType active_network_;
};

} // namespace blockchain::core
