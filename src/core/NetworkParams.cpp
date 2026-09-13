#include "blockcore/core/NetworkParams.hpp"

namespace blockchain::core {

// Initialize to Mainnet by default
NetworkType NetworkParams::active_network_ = NetworkType::kMainnet;

NetworkParams::NetworkParams(NetworkType type, std::string name, std::array<Byte, 4> magic,
                             std::uint16_t p2p_port, std::uint16_t rpc_port, std::vector<std::string> seeds,
                             Timestamp gen_time, std::uint32_t gen_target, std::uint32_t gen_nonce,
                             std::string gen_message, Amount gen_reward)
    : type_(type), name_(std::move(name)), magic_(magic), default_port_(p2p_port), default_rpc_port_(rpc_port),
      seed_nodes_(std::move(seeds)), genesis_timestamp_(gen_time), genesis_target_(gen_target),
      genesis_nonce_(gen_nonce), genesis_message_(std::move(gen_message)), genesis_reward_(gen_reward) {}

void NetworkParams::setActiveNetwork(NetworkType type) noexcept {
    active_network_ = type;
}

const NetworkParams& NetworkParams::active() noexcept {
    switch (active_network_) {
        case NetworkType::kMainnet: return mainnet();
        case NetworkType::kTestnet: return testnet();
        case NetworkType::kRegtest: return regtest();
    }
    return mainnet(); // Fallback
}

const NetworkParams& NetworkParams::mainnet() noexcept {
    static const NetworkParams params{
        NetworkType::kMainnet,
        "mainnet",
        {Byte{'B'}, Byte{'L'}, Byte{'K'}, Byte{'C'}},
        8333,
        8332,
        {"13.52.204.14", "18.222.10.87"}, // Placeholder static seeds for Mainnet
        1789273052,                       // Epoch when Phase 14 was implemented
        0x1d00ffff,                       // Genesis target
        2083236893,                       // Genesis nonce (fake for now, normally requires mining)
        "BlockCore Genesis - 2026",
        50ULL * 100'000'000ULL            // 50 coins reward
    };
    return params;
}

const NetworkParams& NetworkParams::testnet() noexcept {
    static const NetworkParams params{
        NetworkType::kTestnet,
        "testnet",
        {Byte{'B'}, Byte{'L'}, Byte{'K'}, Byte{'T'}},
        18333,
        18332,
        {"testnet-seed.blockcore.network"},
        1789273052,
        0x1d00ffff,
        0, // Nonce
        "BlockCore Testnet Genesis",
        50ULL * 100'000'000ULL
    };
    return params;
}

const NetworkParams& NetworkParams::regtest() noexcept {
    static const NetworkParams params{
        NetworkType::kRegtest,
        "regtest",
        {Byte{'R'}, Byte{'E'}, Byte{'G'}, Byte{'T'}},
        18444,
        18443,
        {}, // No seeds for local regtest
        0,
        0x207fffff, // Lowest difficulty
        0, // Nonce
        "BlockCore Regtest",
        50ULL * 100'000'000ULL
    };
    return params;
}

} // namespace blockchain::core
