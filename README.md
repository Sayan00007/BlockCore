# BlockCore — P2P Blockchain Node

A production-ready, highly optimized, multi-threaded Peer-to-Peer blockchain node built with Modern C++ (C++20/C++23).

## Architecture

```
BlockCore/
├── include/blockcore/     # Public headers (module-based namespaces)
│   ├── core/              # Ledger, Block, Transaction, Crypto, Consensus
│   ├── net/               # P2P networking, wire protocol, peer management
│   ├── storage/           # Persistence abstractions (WAL, MemoryStorage)
│   └── util/              # Logger, ThreadPool, infrastructure
├── src/                   # Implementation files
│   ├── core/
│   ├── net/
│   ├── storage/
│   ├── util/
│   └── cli/               # Node executable entry point
├── tests/                 # GoogleTest unit tests
├── cmake/                 # CMake modules (CompilerFlags, Dependencies)
├── Dockerfile             # Multi-stage: builder → test → runtime
└── docker-compose.yml     # 3-node local testnet orchestration
```

## Quick Start

### Build

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel $(nproc)
```

### Test

```bash
cd build && ctest --output-on-failure --parallel $(nproc)
```

### Docker Testnet

```bash
docker compose up --build -d    # Launch 3-node testnet
docker compose logs -f          # Stream logs
docker compose down -v          # Tear down
```

### Cloud Deployment Guidelines

When deploying `blockcore_node` to a cloud provider (AWS, GCP, Azure, etc.) or a public VPS, adhere to the following network architecture and security rules:

1. **P2P Port (Default `8333`):** This port **must** be open to the internet (0.0.0.0/0) in your cloud firewall/security groups. This allows the node to connect to peers and participate in the network.
2. **RPC Port (Default `8332`):** This port **MUST NOT** be exposed to the public internet. It should be strictly bound to `localhost` (`127.0.0.1`) or a secure internal VPC network. Access to the RPC port grants full control over the node's wallet and operations. Use SSH tunneling to interact with the RPC server remotely.

### Sanitizer Builds

```bash
# AddressSanitizer
cmake -B build-asan -DCMAKE_BUILD_TYPE=Debug -DBLOCKCORE_ENABLE_ASAN=ON
cmake --build build-asan

# ThreadSanitizer
cmake -B build-tsan -DCMAKE_BUILD_TYPE=Debug -DBLOCKCORE_ENABLE_TSAN=ON
cmake --build build-tsan
```

## Technology Stack

| Component     | Technology                          |
|---------------|-------------------------------------|
| Language      | C++23 (GCC 13+ / Clang 15+)        |
| Build System  | CMake 3.24+, Ninja                  |
| Networking    | Standalone Asio (non-Boost)         |
| Crypto        | OpenSSL 1.1.1+                      |
| Logging       | spdlog                              |
| JSON          | nlohmann/json                       |
| Testing       | GoogleTest + GMock                  |
| CLI           | CLI11                               |
| Containers    | Docker, Docker Compose              |

## License

MIT
