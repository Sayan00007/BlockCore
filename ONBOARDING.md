# BlockCore: Developer Onboarding & Architecture Guide

Welcome to **BlockCore**, a modern, high-performance, decentralized Layer-1 blockchain platform engineered in ISO C++23, paired with a cross-platform desktop and web wallet application built on Next.js 16, React 19, and Tauri v2.

This guide provides end-to-end technical onboarding for software engineers, blockchain architects, DevOps practitioners, and security auditors. It covers prerequisites, step-by-step compilation, node configuration, wallet execution, deep subsystem breakdowns, and developer runbooks.

---

## Table of Contents

1. [Executive Summary & Repository Overview](#1-executive-summary--repository-overview)
2. [System Prerequisites & Environment Setup Matrix](#2-system-prerequisites--environment-setup-matrix)
3. [C++ Blockchain Node: Build, Configuration, and Execution](#3-c-blockchain-node-build-configuration-and-execution)
   - [FetchContent Dependency Architecture](#31-fetchcontent-dependency-architecture)
   - [Step-by-Step Build Commands (Windows, Linux, macOS)](#32-step-by-step-build-commands)
   - [Running the Test Suite & Test Binary Catalog](#33-running-the-test-suite--test-binary-catalog)
   - [Node Configuration: blockcore.conf](#34-node-configuration-blockcoreconf)
   - [CLI Flags Reference (blockcore_node)](#35-cli-flags-reference-blockcore_node)
   - [Consensus & Network Parameters Matrix](#36-consensus--network-parameters-matrix)
   - [Auxiliary Tools & Scripts (blockcore_cli, mine_genesis, Stratum)](#37-auxiliary-tools--scripts)
4. [Wallet-UI Application: Build, Configuration, and Execution](#4-wallet-ui-application-build-configuration-and-execution)
   - [Technology Stack & Frontend Architecture](#41-technology-stack--frontend-architecture)
   - [Tauri v2 Desktop Configuration & Permissions](#42-tauri-v2-desktop-configuration--permissions)
   - [Development Mode Execution (Web vs Desktop)](#43-development-mode-execution)
   - [Production Packaging & Bundling (Static Export vs Native Installers)](#44-production-packaging--bundling)
   - [Environment Variables, Docker & Ingress Proxy](#45-environment-variables-docker--ingress-proxy)
5. [Architecture & Subsystem Walkthroughs](#5-architecture--subsystem-walkthroughs)
   - [High-Level System Architecture Diagram](#51-high-level-system-architecture-diagram)
   - [Tauri Subprocess Supervisor & Daemon Lifecycle](#52-tauri-subprocess-supervisor--daemon-lifecycle)
   - [HTTP JSON-RPC 2.0 Communication Bridge](#53-http-json-rpc-20-communication-bridge)
   - [End-to-End User Flow Walkthroughs](#54-end-to-end-user-flow-walkthroughs)
   - [Deep Subsystem Breakdowns](#55-deep-subsystem-breakdowns)
     - [Subsystem 1: Multi-Threaded P2P Networking (Asio)](#551-multi-threaded-p2p-networking-asio)
     - [Subsystem 2: LevelDB Storage & State Persistence](#552-leveldb-storage--state-persistence)
     - [Subsystem 3: Proof-of-Work Consensus & Mining Engine](#553-proof-of-work-consensus--mining-engine)
     - [Subsystem 4: JSON-RPC 2.0 API Server & Static Web Host](#554-json-rpc-20-api-server--static-web-host)
     - [Subsystem 5: Post-Quantum Cryptography (NIST Dilithium2 via liboqs)](#555-post-quantum-cryptography-nist-dilithium2-via-liboqs)
     - [Subsystem 6: RingCT Confidential Transactions (v3)](#556-ringct-confidential-transactions-v3)
6. [Complete Repository Directory Tree & File Catalog](#6-complete-repository-directory-tree--file-catalog)
7. [Developer Runbook, Troubleshooting & FAQs](#7-developer-runbook-troubleshooting--faqs)

---

## 1. Executive Summary & Repository Overview

BlockCore is architected as a **dual-tier decentralized ledger**:

```
+-----------------------------------------------------------------------------+
|                         BLOCKCORE PLATFORM OVERVIEW                         |
+-----------------------------------------------------------------------------+
|                                                                             |
|   +---------------------------------------------------------------------+   |
|   |                  TIER 2: CLIENT APPLICATION LAYER                   |   |
|   |                              (wallet-ui)                            |   |
|   |                                                                     |   |
|   |  - Desktop App: Tauri v2.11.3 (Rust Supervisor + Native Webview)    |   |
|   |  - Web Frontend: Next.js 16.3.5 (App Router, Static Export out/)   |   |
|   |  - Component Model: React 19.2.8 Client Components ("use client")   |   |
|   |  - Design System: Custom Glassmorphic Dark-Mode UI                  |   |
|   +----------------------------------+----------------------------------+   |
|                                      |                                      |
|                                      | JSON-RPC 2.0 over HTTP POST          |
|                                      | Port 8332 or /rpc Reverse Proxy      |
|                                      v                                      |
|   +---------------------------------------------------------------------+   |
|   |                  TIER 1: CONSENSUS & NODE LAYER                     |   |
|   |                         (blockcore_node)                            |   |
|   |                                                                     |   |
|   |  - Standard: ISO C++23 (-std=c++23 / MSVC v143)                     |   |
|   |  - Networking: Multi-Threaded Standalone Asio (Wire framing, IBD)   |   |
|   |  - State Storage: Google LevelDB (Atomic batches, 64MB buffer)     |   |
|   |  - Consensus: PoW Double-SHA256 (88-byte headers, compact nBits)    |   |
|   |  - Classical Crypto: Secp256k1 (BIP32/39/44 HD wallet, Base58 0x1B)|   |
|   |  - Post-Quantum Crypto: NIST Dilithium2 via liboqs (Base58 0x1C)   |   |
|   |  - Privacy: RingCT v3 (Pedersen commitments, Bulletproofs, rings)  |   |
|   |  - Smart Contracts: Wasm3 VM Engine integration                    |   |
|   |  - RPC Server: cpp-httplib asynchronous daemon                      |   |
|   +---------------------------------------------------------------------+   |
|                                                                             |
+-----------------------------------------------------------------------------+
```

### Key Highlights
- **Modern C++23 Core**: Enforces C++23 standards (`cmake/CompilerFlags.cmake`), leveraging `std::jthread`, `std::span`, concepts, `std::expected`-style monadic error handling (`Result<T>`), and standalone Asio without heavy Boost overhead.
- **Zero-External Build Headaches**: Automatically provisions dependencies (LevelDB, liboqs, wasm3, spdlog, nlohmann/json, cpp-httplib, CLI11, GTest) via CMake `FetchContent`.
- **Hybrid Cryptography**: First-class support for both classical ECDSA (Secp256k1) and Post-Quantum Signatures (Dilithium2), paving the path for quantum-resistant blockchains.
- **Monero-Style Privacy**: Full architectural support for Confidential Transactions (v3) masking input/output amounts via Pedersen Commitments ($C = r \cdot G + v \cdot H$) and Bulletproof range proofs, with decoy ring mixing and Key Images ($I = x \cdot H(P)$) preventing double-spending.
- **Unified Client Experience**: A single codebase (`wallet-ui`) serves as both a lightweight static web dashboard and an installer-ready desktop application with native process management.

---

## 2. System Prerequisites & Environment Setup Matrix

Before building the BlockCore node or the wallet interface, ensure your environment meets the minimum toolchain requirements.

### System Comparison Matrix

| Component | Windows 10/11 (x64) | Linux (Ubuntu 24.04+ / Debian 12) | macOS (13+ Ventura / Sonoma) |
|---|---|---|---|
| **C++ Standard** | ISO C++23 (`/std:c++latest`) | ISO C++23 (`-std=c++23`) | ISO C++23 (`-std=c++23`) |
| **Compiler** | Visual Studio 2022 (MSVC v143) | GCC 13+ (`g++-13`) or Clang 15+ | AppleClang 15+ or LLVM Clang |
| **Build Tools** | CMake 3.24+, Ninja (or MSBuild) | CMake 3.24+, Ninja, `build-essential` | CMake 3.24+, Ninja, Xcode CLI |
| **OpenSSL** | OpenSSL-Win64 (v1.1.1 or v3.x) | `libssl-dev` (APT) / `openssl-devel` | `brew install openssl@3` |
| **Desktop Webview**| Microsoft Edge WebView2 Runtime | `libwebkit2gtk-4.1-dev`, `libgtk-3-dev` | WebKit (included in macOS) |
| **Rust Toolchain** | Rust 1.77.2+ (MSVC target) | Rust 1.77.2+ (`x86_64-unknown-linux-gnu`)| Rust 1.77.2+ (Universal / ARM64) |
| **Node.js** | Node.js v20+ LTS (or v24+) | Node.js v20+ LTS | Node.js v20+ LTS |
| **Package Manager**| `npm` 10+ / `pnpm` | `npm` 10+ / `pnpm` | `npm` 10+ / `pnpm` |

### Platform-Specific Setup Commands

#### 1. Windows (x86_64)
1. Install [Visual Studio 2022](https://visualstudio.microsoft.com/) with the **"Desktop development with C++"** workload selected (includes MSVC v143 toolset, Windows 10/11 SDK, and CMake tools).
2. Install [Git for Windows](https://git-scm.com/download/win).
3. Install [Node.js 20+ LTS](https://nodejs.org/).
4. Install [Rust](https://rustup.rs/) via `rustup-init.exe`. Select default `x86_64-pc-windows-msvc`.
5. Install OpenSSL v3.x or v1.1.1 Win64 from [Shining Light Productions](https://slproweb.com/products/Win32OpenSSL.html). Install to default path: `C:\Program Files\OpenSSL-Win64`.
   *(Note: Ensure OpenSSL DLLs / libs are in the `MD` directory: `C:\Program Files\OpenSSL-Win64\lib\VC\x64\MD`).*

#### 2. Linux (Ubuntu 24.04 LTS / Debian 12)
Install all compiler, CMake, OpenSSL, and WebKit GUI libraries:
```bash
sudo apt-get update && sudo apt-get install -y --no-install-recommends \
    build-essential \
    g++-13 \
    gcc-13 \
    cmake \
    ninja-build \
    git \
    pkg-config \
    libssl-dev \
    libwebkit2gtk-4.1-dev \
    libgtk-3-dev \
    libayatana-appindicator3-dev \
    librsvg2-dev \
    curl

# Configure GCC 13 as default
sudo update-alternatives --install /usr/bin/g++ g++ /usr/bin/g++-13 100
sudo update-alternatives --install /usr/bin/gcc gcc /usr/bin/gcc-13 100

# Install Node.js 20 LTS
curl -fsSL https://deb.nodesource.com/setup_20.x | sudo -E bash -
sudo apt-get install -y nodejs

# Install Rust
curl --proto '=https' --tlsv1.2 -sSf https://sh.rustup.rs | sh -s -- -y
source $HOME/.cargo/env
```

#### 3. macOS (Apple Silicon / Intel)
```bash
# Install Xcode Command Line Tools
xcode-select --install

# Install Homebrew dependencies
brew install cmake ninja openssl@3 node rust

# Export OpenSSL environment variable
export OPENSSL_ROOT_DIR=$(brew --prefix openssl@3)
```

---

## 3. C++ Blockchain Node: Build, Configuration, and Execution

The BlockCore node is located in the repository root. CMake strictly enforces **out-of-source builds** (`CMakeLists.txt:18-23`).

### 3.1 FetchContent Dependency Architecture

All third-party libraries (except OpenSSL) are declared in `cmake/Dependencies.cmake` and automatically fetched and compiled during configuration:

| Dependency | Git Repository | Version / Tag | Purpose & CMake Target |
|---|---|---|---|
| **Standalone Asio** | `chriskohlhoff/asio` | `asio-1-30-2` | Proactor async P2P wire networking (`BlockCore::Asio`) |
| **LevelDB** | `google/leveldb` | `1.23` | High-throughput UTXO and block storage (`leveldb`) |
| **liboqs** | `open-quantum-safe/liboqs` | `0.10.1` | Dilithium2 Post-Quantum digital signatures (`oqs`) |
| **wasm3** | `wasm3/wasm3` | `v0.5.0` | WebAssembly Smart Contract runtime engine (`m3`) |
| **spdlog** | `gabime/spdlog` | `v1.14.1` | Async rotating file & color console logging (`spdlog::spdlog`) |
| **nlohmann/json** | `nlohmann/json` | `v3.11.3` | JSON-RPC 2.0 serialization/deserialization (`nlohmann_json::nlohmann_json`) |
| **cpp-httplib** | `yhirose/cpp-httplib` | `v0.18.1` | HTTP server & client daemon (`httplib::httplib`) |
| **CLI11** | `CLIUtils/CLI11` | `v2.4.2` | Command-line argument parsing (`CLI11::CLI11`) |
| **GoogleTest** | `google/googletest` | `v1.15.2` | Test discovery and mocking (`GTest::gtest`, `GTest::gmock`) |

#### Configurable CMake Options (`CMakeLists.txt:41-48`)
- `-DBLOCKCORE_BUILD_TESTS=ON` (Default: `ON`) — Builds GoogleTest test binaries.
- `-DBLOCKCORE_BUILD_CLI=ON` (Default: `ON`) — Builds `blockcore_node`, `blockcore_cli`, `mine_genesis`.
- `-DBLOCKCORE_ENABLE_ASAN=ON` (Default: `OFF`) — AddressSanitizer.
- `-DBLOCKCORE_ENABLE_TSAN=ON` (Default: `OFF`) — ThreadSanitizer.
- `-DBLOCKCORE_ENABLE_UBSAN=ON` (Default: `OFF`) — UndefinedBehaviorSanitizer.
- `-DBLOCKCORE_ENABLE_LTO=ON` (Default: `OFF`) — Link-Time Optimization (`IPO`).
- `-DBLOCKCORE_ENABLE_COVERAGE=ON` (Default: `OFF`) — Code coverage flags.

---

### 3.2 Step-by-Step Build Commands

#### Windows (Ninja / Visual Studio 2022)
Open **Developer PowerShell for VS 2022** (or standard PowerShell with MSVC tools in path):

```powershell
# Navigate to repository root
cd c:\Users\SAYAN\Project\BlockCore

# Option A: Fast Ninja Build (Recommended)
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel

# Option B: Multi-Configuration Visual Studio Solution
cmake -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release --parallel
```
*Executables generated*:
- `build/src/cli/blockcore_node.exe` (or `build/src/cli/Release/blockcore_node.exe`)
- `build/src/cli/blockcore_cli.exe`
- `build/src/cli/mine_genesis.exe`

#### Linux (GCC-13 / Ninja)
```bash
cd /path/to/BlockCore
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_COMPILER=g++-13
cmake --build build --parallel $(nproc)
```

#### macOS (Clang / Ninja)
```bash
cd /path/to/BlockCore
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DOPENSSL_ROOT_DIR=$(brew --prefix openssl@3)
cmake --build build --parallel $(sysctl -n hw.ncpu)
```

---

### 3.3 Running the Test Suite & Test Binary Catalog

The test suite consists of **20 modular GoogleTest binaries** covering consensus, storage, networking, cryptography, and wallets:

#### Run All Tests via CTest
```powershell
# Windows / Linux / macOS
cd build
ctest -C Release --output-on-failure --parallel 4
```

#### Test Executable Catalog (`tests/CMakeLists.txt`)
You can execute individual test targets directly:

| Test Binary | Source File | Subsystem Under Test |
|---|---|---|
| `test_wallet` | `tests/wallet/test_wallet.cpp` | BIP39 mnemonics, BIP44 key derivation, PQC keypairs |
| `test_wallet_manager`| `tests/wallet/test_wallet_manager.cpp` | UTXO tracking, standard & RingCT transaction creation |
| `test_block` | `tests/core/test_block.cpp` | 88-byte header serialization, block hashing |
| `test_transaction` | `tests/core/test_transaction.cpp` | v1 standard, v2 WASM, and v3 RingCT serialization |
| `test_chain` | `tests/core/test_chain.cpp` | Ledger state, UTXO diffs, fork validation, undo-blocks |
| `test_base58` | `tests/core/test_base58.cpp` | Base58 & Base58Check encoding/decoding |
| `test_crypto` | `tests/core/test_crypto.cpp` | SHA-256, secp256k1, liboqs Dilithium2, Pedersen commitments |
| `test_merkle` | `tests/core/test_merkle.cpp` | Merkle tree generation and verification |
| `test_mempool` | `tests/core/test_mempool.cpp` | Transaction admission, double-spend check, fee sorting |
| `test_miner` | `tests/core/test_miner.cpp` | Proof-of-Work loop, target expansion, retarget calculation |
| `test_memory_storage`| `tests/storage/test_memory_storage.cpp`| In-memory storage mock engine |
| `test_binary_storage`| `tests/storage/test_binary_storage.cpp`| Append-only binary WAL storage engine |
| `test_leveldb_storage`| `tests/storage/test_leveldb_storage.cpp`| LevelDB atomic batch writes, key prefixes, scans |
| `test_wire_protocol` | `tests/net/test_wire_protocol.cpp` | 14-byte wire framing, magic bytes, SHA-256 checksums |
| `test_peer_session` | `tests/net/test_peer_session.cpp` | Asio strand-serialized reader/writer queues |
| `test_block_sync_manager`| `tests/net/test_block_sync_manager.cpp`| Initial Block Download (IBD) batch orchestrator |
| `test_message_dispatcher`| `tests/net/test_message_dispatcher.cpp`| Network packet routing to mempool/chain |
| `test_peer_manager` | `tests/net/test_peer_manager.cpp` | Peer discovery, banlist IO, slot management |
| `test_logger` | `tests/util/test_logger.cpp` | spdlog rotating file & console sink behaviors |
| `test_thread_pool` | `tests/util/test_thread_pool.cpp` | Multi-threaded task queues and future resolution |

---

### 3.4 Node Configuration: `blockcore.conf`

The node reads its configuration file from `<datadir>/blockcore.conf` or the path passed via `--conf`. A production template is available at `deploy/blockcore.conf.template`:

```ini
# ==============================================================================
# BlockCore Node Configuration File (blockcore.conf)
# ==============================================================================

# Network Selection: 0 = Mainnet (BLKC), 1 = Testnet (BLKT)
testnet=0

# Storage directory for blocks, LevelDB state, wallet.dat, and blockcore.log
datadir=./data

# P2P Consensus Wire Protocol Listen Port (Mainnet default: 8333, Docker: 9333)
port=8333

# JSON-RPC HTTP Server Port & Bind Host
rpcport=8332
rpchost=127.0.0.1

# HTTP Basic Authentication Credentials (Empty = Auth Disabled)
rpcuser=blockcore_rpc_admin
rpcpassword=CHANGEME_SECURE_PASSWORD

# Proof-of-Work Mining: 1 = Enable in-process CPU miner, 0 = Disabled
mine=0

# Detach process to background daemon: 1 = Enabled, 0 = Foreground
daemon=0

# Verbose Debug Logging: 1 = Debug level, 0 = Info level
debug=0
```

#### Logging Architecture (`src/util/Logger.cpp`)
- **File Sink**: Writes to `<datadir>/blockcore.log` using `spdlog::sinks::rotating_file_sink_mt` (10 MB per file, max 3 backups).
- **Console Sink**: Colorized terminal output using `spdlog::sinks::stdout_color_sink_mt`.
- **Pattern**: `[%Y-%m-%d %H:%M:%S.%e] [%^%l%$] [%t] %v`.

---

### 3.5 CLI Flags Reference (`blockcore_node`)

Command-line flags parsed by `CLI11` in `src/cli/main.cpp:82-120`:

| Option | Flag | Type | Description |
|---|---|---|---|
| `-p` | `--port` | `uint16_t` | P2P consensus wire listen port (overrides config) |
| | `--rpcport` | `uint16_t` | JSON-RPC HTTP server listen port |
| `-d` | `--datadir` | `string` | Data directory for blocks and logs (default: `./data`) |
| `-c` | `--conf` | `string` | Path to `blockcore.conf` (default: `<datadir>/blockcore.conf`) |
| `-s` | `--seed` | `vector<string>`| Seed node(s) to connect to (format: `host:port`) |
| `-m` | `--mine` | `flag` | Enables in-process CPU Proof-of-Work mining thread |
| | `--daemon` | `flag` | Detaches process into background daemon |
| | `--testnet` | `flag` | Runs on Testnet (`BLKT`) instead of Mainnet (`BLKC`) |
| | `--debug` | `flag` | Enables verbose debug logging |
| | `--wallet-info`| `flag` | Prints wallet addresses, balance, and exits |
| | `--wallet-new-address`| `flag`| Generates a new address in `wallet.dat` and exits |
| | `--wallet-send`| `string` | Sends BXC via CLI (`address,amount`) and exits |

---

### 3.6 Consensus & Network Parameters Matrix

Consensus constants defined in `src/core/NetworkParams.cpp:29-78`:

| Parameter | Mainnet | Testnet | Regtest |
|---|---|---|---|
| **Magic Bytes** | `BLKC` (`0x42 0x4C 0x4B 0x43`) | `BLKT` (`0x42 0x4C 0x4B 0x54`) | `REGT` (`0x52 0x45 0x47 0x54`) |
| **Default P2P Port**| `8333` (Docker: `9333`) | `18333` | `18444` |
| **Default RPC Port**| `8332` | `18332` | `18443` |
| **Seed Nodes** | `13.52.204.14`, `18.222.10.87` | `testnet-seed.blockcore.network` | *None* |
| **Genesis Timestamp**| `1789402913` (Sept 2026) | `1789273052` | `0` |
| **Genesis Nonce** | `148692` | `0` | `0` |
| **Genesis Target** | `0x207fffff` (Compact nBits) | `0x207fffff` | `0x207fffff` |
| **Genesis Message**| `"BlockCore Mainnet Genesis - Sept 2026"` | `"BlockCore Testnet Genesis"` | `"BlockCore Regtest"` |
| **Block Reward** | `100,000,000` satoshis (1 BXC) | `100,000,000` satoshis | `100,000,000` satoshis |
| **Target Block Time**| `600` seconds (10 mins) | `600` seconds | `600` seconds |
| **Retarget Epoch** | `10` blocks (dynamic) / `2016` | `10` blocks | `10` blocks |

---

### 3.7 Auxiliary Tools & Scripts

#### 1. `blockcore_cli` (`src/cli/cli_main.cpp`)
A standalone CLI tool for wallet operations and node RPC interaction:
```bash
# Display node blockchain status
./build/src/cli/blockcore_cli info

# Derive a new Secp256k1 address
./build/src/cli/blockcore_cli getnewaddress --type legacy

# Derive a new Quantum-Safe Dilithium2 address
./build/src/cli/blockcore_cli getnewaddress --type pqc

# Query wallet balance across all owned addresses
./build/src/cli/blockcore_cli balance

# Construct, sign, and broadcast an offline transaction
./build/src/cli/blockcore_cli send CAa9pJzmwjELgNxumFkEStnqmedRrnw7Rf 50000000
```

#### 2. `mine_genesis` (`src/cli/mine_genesis.cpp`)
A utility to compute nonces for new genesis blocks when tweaking network parameters:
```bash
./build/src/cli/mine_genesis
```

#### 3. Stratum Mining Proxy (`scripts/stratum_proxy.py`)
Bridges external ASIC/GPU mining hardware speaking the **Stratum v1 TCP protocol** (port `3333`) to the node's JSON-RPC HTTP server (`getminingwork` / `submitblock`):
```bash
python scripts/stratum_proxy.py
# Listens on 0.0.0.0:3333 and bridges to http://127.0.0.1:8332
```

---

## 4. Wallet-UI Application: Build, Configuration, and Execution

The `wallet-ui` application is located in `wallet-ui/`. It combines **Next.js 16** and **Tauri v2** into a unified codebase.

### 4.1 Technology Stack & Frontend Architecture

- **Framework**: [Next.js 16.3.5](https://nextjs.org/) App Router (`wallet-ui/src/app/`).
- **Runtime**: [React 19.2.8](https://react.dev/) client components (`"use client"`).
- **Language**: TypeScript 5 (`tsconfig.json`).
- **Static Export**: `output: 'export'` configured in `wallet-ui/next.config.ts`, generating zero-runtime pure static assets into `wallet-ui/out/`.
- **Styling**: Native glassmorphism CSS in `wallet-ui/src/app/globals.css` using backdrop filters (`backdrop-filter: blur(12px)`), dark gradients, and responsive cards.

---

### 4.2 Tauri v2 Desktop Configuration & Permissions

The desktop shell is managed via Tauri v2.11.3:
- **Manifest (`wallet-ui/src-tauri/tauri.conf.json`)**:
  - `build.frontendDist`: `"../out"` — loads the static export produced by Next.js.
  - `build.devUrl`: `"http://localhost:3000"` — live dev reload server.
  - `build.beforeDevCommand`: `"npm run dev"` — starts Next.js in background.
  - `build.beforeBuildCommand`: `"npm run build"` — compiles static export before bundling.
  - `bundle.targets`: `"all"` — builds MSI, AppImage, DEB, DMG.
- **Capabilities & Permissions (`wallet-ui/src-tauri/capabilities/default.json`)**:
  - Security ACL profile identifier: `"default"`.
  - Windows: `["main"]`.
  - Permissions: `["core:default"]`.

---

### 4.3 Development Mode Execution

#### A. Web Browser Development Mode
Runs Next.js development server with hot-module reloading:
```bash
cd wallet-ui
npm install
npm run dev
# Open browser at http://localhost:3000
```

#### B. Desktop Development Mode (Tauri v2)
Requires the C++ node to be compiled first:
```bash
# 1. Compile C++ node in Debug or Release
cmake -B build -S . -DCMAKE_BUILD_TYPE=Debug
cmake --build build

# 2. Launch Tauri Desktop Environment
cd wallet-ui
npm install
npm run tauri dev
```
Tauri launches the Next.js dev server, executes the Rust daemon supervisor, starts `blockcore_node.exe`, and opens the native desktop webview window.

---

### 4.4 Production Packaging & Bundling

#### A. Static Web Export (For Nginx / Cloudflare Pages)
```bash
cd wallet-ui
npm install
npm run build
```
Compiled static assets are generated in `wallet-ui/out/` (`index.html`, `_next/static/`, etc.).

#### B. Native Desktop Installer Bundles
```bash
cd wallet-ui
npm run tauri build
```
Production packages are emitted in `wallet-ui/src-tauri/target/release/bundle/`:
- **Windows**: `.msi` Windows Installer & standalone `.exe`
- **Linux**: `.deb` Debian package & standalone `.AppImage`
- **macOS**: `.dmg` Disk Image & `.app` bundle

---

### 4.5 Environment Variables, Docker & Ingress Proxy

#### Configuration Precedence (`wallet-ui/src/app/api.ts`)
The RPC client resolves endpoints in four prioritized steps:
1. Explicit function argument (`customEndpoint`).
2. Browser `localStorage.getItem('blockcore_rpc_url')`.
3. Build-time environment variable `process.env.NEXT_PUBLIC_RPC_URL`.
4. Default fallback: `/rpc` (forwarded via reverse proxy).

#### Docker Deployment (`deploy/Dockerfile.wallet`)
A multi-stage container builds the static bundle and serves it via Alpine Nginx:
```bash
# Build wallet container
docker build -f deploy/Dockerfile.wallet -t blockcore-wallet:latest .

# Run container on port 80
docker run -d -p 80:80 blockcore-wallet:latest
```

#### Production Reverse Proxy (`deploy/nginx.conf`)
The Nginx config handles edge ingress:
- Serves static assets from `/usr/share/nginx/html`.
- Proxies `/rpc` to backend node `http://127.0.0.1:8332`.
- Enforces rate limiting: `limit_req_zone $rate_limit_key zone=rpc_limit:10m rate=10r/s burst=20 nodelay`.
- Restricts payload body size: `client_max_body_size 2M`.
- Handles CORS preflight headers (`Access-Control-Allow-Origin`, `POST, OPTIONS`).

---

## 5. Architecture & Subsystem Walkthroughs

### 5.1 High-Level System Architecture Diagram

```
+----------------------------------------------------------------------------------------------------+
|                                    BLOCKCORE SYSTEM ARCHITECTURE                                   |
+----------------------------------------------------------------------------------------------------+

     [ USER INTERACTION ]
       |             |
       v             v
+--------------+ +----------------------------------------------------------------------------------+
|  Web Browser | | Desktop Tauri Shell (src-tauri)                                                  |
|  (Local/CDN) | |  - Rust Supervisor (src/lib.rs) ---> Spawns & kills child blockcore_node process |
|  Next.js 16  | |  - Native Webview (Windows WebView2 / Linux WebKitGTK / macOS WebKit)            |
+-------+------+ +----------------------------------------+-----------------------------------------+
        |                                                 |
        +-----------------------+-------------------------+
                                |
                                | HTTP POST (JSON-RPC 2.0)
                                | Endpoint: http://127.0.0.1:8332 or /rpc
                                v
+----------------------------------------------------------------------------------------------------+
| C++ BLOCKCHAIN NODE (blockcore_node)                                                               |
|                                                                                                    |
|  +----------------------------------------------------------------------------------------------+  |
|  | JSON-RPC API SERVER (rpc::RpcServer / cpp-httplib)                                           |  |
|  | - Port: 8332 | Basic Auth (rpcuser/rpcpassword) | CORS Enabled | Embedded ./web Host         |  |
|  | - 16 Methods: getblockchaininfo, getbalance, getnewaddress, sendtoaddress, generatetoaddress...|  |
|  +--------------------------------+-------------------------------------------------------------+  |
|                                   |                                                                |
|                                   v                                                                |
|  +----------------------------------------------------------------------------------------------+  |
|  | WALLET ENGINE (wallet::Wallet & wallet::WalletManager)                                       |  |
|  | - BIP39 12-word mnemonics & PBKDF2 seed generation                                           |  |
|  | - BIP44 HD derivation path (m/44'/0'/0'/0/i) for Secp256k1 Legacy addresses (0x1B)          |  |
|  | - Standalone keypairs for NIST Dilithium2 Post-Quantum addresses (0x1C)                      |  |
|  | - UTXO tracking & RingCT v3 confidential transaction builder (Bulletproofs, 11-member rings)  |  |
|  +--------------------------------+-------------------------------------------------------------+  |
|                                   |                                                                |
|                   +---------------+---------------+                                                |
|                   |                               |                                                |
|                   v                               v                                                |
|  +--------------------------------+   +---------------------------------------------------------+  |
|  | TRANSACTION POOL (core::Mempool|   | CONSENSUS & LEDGER STATE MACHINE (core::Chain)          |  |
|  | - In-memory pending tx index   |   | - Shared mutex protection (std::shared_mutex)           |  |
|  | - Fee-rate priority sorting    |   | - PoW verification (meetsDifficulty, compact nBits)     |  |
|  | - Orphan transaction tracking  |   | - UTXO set maintenance (applyUtxoDiff)                  |  |
|  | - Double-spend rejection       |   | - Spent Key Image tracker (spent_key_images_)           |  |
|  +----------------+---------------+   | - Undo-Block rollback reorganization (max depth 100)    |  |
|                   |                   +---------------------------+-----------------------------+  |
|                   |                                               |                                |
|                   v                                               v                                |
|  +--------------------------------+   +---------------------------------------------------------+  |
|  | PROOF-OF-WORK MINING ENGINE    |   | STORAGE PERSISTENCE ENGINE (storage::LevelDbStorage)    |  |
|  | - core::Miner (Background loop)|   | - Key Prefixes: 'b' (block), 'h' (height),              |  |
|  | - mining::Miner (Coinbase BIP34|   |                 'u' (UTXO, 37 bytes), 'm' (metadata)    |  |
|  | - RPC Mining (getminingwork)   |   | - Atomic Write Batches (leveldb::WriteBatch)            |  |
|  | - Stratum v1 Proxy (port 3333) |   | - Snappy compression & 64 MB write buffer               |  |
|  +--------------------------------+   +---------------------------------------------------------+  |
|                                                                                                    |
|  +----------------------------------------------------------------------------------------------+  |
|  | P2P CONSENSUS WIRE NETWORK (net::AsioNetworkProtocol & net::PeerManager)                     |  |
|  | - Standalone Asio Proactor pattern with thread pool dispatch                                 |  |
|  | - 14-byte WireHeader: [Magic 4B][MsgType 2B][Length 4B][SHA-256 Checksum 4B]                 |  |
|  | - Strand-serialized TCP connections (net::PeerSession)                                       |  |
|  | - Initial Block Download (IBD) manager (net::BlockSyncManager)                               |  |
|  +----------------------------------------------------------------------------------------------+  |
|                                                                                                    |
+----------------------------------------------------------------------------------------------------+
```

---

### 5.2 Tauri Subprocess Supervisor & Daemon Lifecycle

In desktop mode, the Rust binary (`wallet-ui/src-tauri/src/lib.rs`) supervises the C++ node daemon:

```rust
// wallet-ui/src-tauri/src/lib.rs
pub fn run() {
  // Spawns the node process relative to workspace build output
  let node_process = std::process::Command::new("../../build/src/cli/Debug/blockcore_node.exe")
      .spawn()
      .ok();

  tauri::Builder::default()
    .setup(|app| {
      if cfg!(debug_assertions) {
        app.handle().plugin(tauri_plugin_log::Builder::default().build())?;
      }
      Ok(())
    })
    .run(tauri::generate_context!())
    .expect("error while running tauri application");

  // Guaranteed cleanup: kill node process when desktop window exits
  if let Some(mut child) = node_process {
      let _ = child.kill();
      let _ = child.wait();
  }
}
```
*Lifecycle Behavior*:
1. When the Tauri desktop app starts, it invokes `run()`.
2. `std::process::Command` attempts to launch `blockcore_node.exe`. If the binary is missing or on another path, `.ok()` converts the failure to `None` without crashing the UI, allowing remote node connections.
3. When the user closes the desktop window, execution drops past `.run(...)`, where `child.kill()` and `child.wait()` terminate the background daemon to avoid zombie background processes.

---

### 5.3 HTTP JSON-RPC 2.0 Communication Bridge

Frontend-to-backend communication is unified via JSON-RPC 2.0 (`wallet-ui/src/app/api.ts`):

```typescript
// wallet-ui/src/app/api.ts
export const rpcCall = async (
  method: string,
  params: unknown[] = [],
  customEndpoint?: string
) => {
  const endpoint = customEndpoint || getRpcUrl();
  const res = await fetch(endpoint, {
    method: 'POST',
    headers: { 'Content-Type': 'application/json' },
    body: JSON.stringify({
      jsonrpc: '2.0',
      id: 1,
      method,
      params,
    }),
  });

  if (!res.ok) {
    throw new Error(`HTTP error ${res.status}: ${res.statusText}`);
  }

  const json = await res.json();
  if (json.error) {
    throw new Error(json.error.message || JSON.stringify(json.error));
  }
  return json.result;
};
```

---

### 5.4 End-to-End User Flow Walkthroughs

#### Flow 1: Node Healthcheck & Synchronization Polling
1. Upon loading `wallet-ui/src/app/page.tsx`, `useEffect` schedules `fetchData()` on a 5000ms recurring interval.
2. Sends `rpcCall("getblockchaininfo")`.
3. The node's `RpcServer::Impl::handleRequest` reads `chain.height()` and `chain.tip()`, responding with `{"blocks": N, "bestblockhash": "00000..."}`.
4. UI displays `"Synced at Block #N"` with a green indicator, or `"Offline"` with a red indicator if the fetch fails.

#### Flow 2: Account & Address Generation (ECDSA vs Dilithium2)
1. **Wallet Entropy**: The node generates 128 bits of entropy via OpenSSL `RAND_bytes()` (`src/wallet/Wallet.cpp:53`), producing a 12-word BIP39 mnemonic. PBKDF2 HMAC-SHA512 derives the master HD root node.
2. **Address Types**:
   - **Legacy (Secp256k1)**: Calls `rpcCall("getnewaddress", ["legacy"])`. The node derives `m/44'/0'/0'/0/i`, extracts the 33-byte compressed public key, hashes it via `doubleSha256` truncated to 20 bytes (`PubKeyHash`), and attaches prefix byte `0x1B` (`AddressType::LEGACY`).
   - **Quantum-Safe (Dilithium2 PQC)**: Calls `rpcCall("getnewaddress", ["pqc"])`. The node invokes `liboqs` to generate a Dilithium2 keypair (1313-byte pubkey, 2529-byte privkey), hashes the pubkey to 20 bytes, and attaches prefix byte `0x1C` (`AddressType::PQC`). Keys are saved in `standalone_keys_` in `wallet.dat`.
3. Keys are persisted asynchronously to `wallet.dat` via the node's `util::ThreadPool`.

#### Flow 3: Balance Querying & Coin Control (UTXO Tracking)
1. `fetchData()` calls `rpcCall("getbalance")`.
2. The node calls `wallet_manager->getBalance()`, summing all tracked UTXO values. Satoshis are formatted with commas; the UI divides by $10^8$ to show BXC.
3. The UI queries `rpcCall("listunspent", [address])`.
4. The node calls `chain.getUtxosByAddress()`, returning an array of `{txid, vout, amount, scriptPubKey, confirmations}`.
5. The "Coin Control" tab renders individual UTXOs with confirmation depths.

#### Flow 4: Transaction Creation & Broadcasting
1. **Standard Transaction**:
   - The user inputs recipient and amount. The UI converts BXC to satoshis and calls `rpcCall("sendtoaddress", [to_address, satoshis])`.
   - Node selects UTXOs, creates outputs for recipient and change, signs inputs with ECDSA or Dilithium2 (`[Push len][Signature][Push len][PubKey]`), and adds the transaction to `core::Mempool`.
   - The node broadcasts transaction inventory via `net::INetworkProtocol::broadcastInvTx()`.
2. **RingCT Confidential Transaction (v3)**:
   - Handled via `wallet_manager->createRingCtTransaction(to_address, amount, fee, ring_size = 11)`.
   - Selects 10 random decoy outpoints via `chain.getRandomUtxos(10)` and mixes them with the true input.
   - Computes Key Image $I = x \cdot H(P)$ to prevent double-spending.
   - Generates Pedersen commitments $C = r \cdot G + v \cdot H$ and 675-byte Bulletproof range proofs.
   - Signs ring with LSAG ring signature. The resulting version 3 transaction is broadcast via `sendrawtransaction`.

#### Flow 5: In-Browser Mining Trigger
1. User clicks **"⛏ Mine 1 Block"** in the wallet UI.
2. Sends `rpcCall("generatetoaddress", [1, rewardAddress])`.
3. Node instantiates `mining::Miner miner(chain, mempool)`.
4. Assembles a block with a BIP34 coinbase transaction paying 1 BXC reward to the address, computes the Merkle root, executes the Proof-of-Work loop until `meetsDifficulty()` passes, commits the block to LevelDB, and broadcasts it across all P2P peers.

---

### 5.5 Deep Subsystem Breakdowns

#### 5.5.1 Multi-Threaded P2P Networking (Asio)
- **Primary Source Files**:
  - Headers: `include/blockcore/net/WireProtocol.hpp`, `include/blockcore/net/AsioNetworkProtocol.hpp`, `include/blockcore/net/PeerSession.hpp`, `include/blockcore/net/PeerManager.hpp`, `include/blockcore/net/BlockSyncManager.hpp`
  - Implementation: `src/net/WireProtocol.cpp`, `src/net/AsioNetworkProtocol.cpp`, `src/net/PeerSession.cpp`, `src/net/PeerManager.cpp`, `src/net/BlockSyncManager.cpp`
- **14-Byte Wire Framing Protocol (`WireProtocol.hpp:7-16,33-50`)**:
  ```
  +------------------+--------------------+----------------------+--------------------+
  |  Magic (4 Bytes) | Msg Type (2 Bytes) | Payload Len (4 Bytes)| Checksum (4 Bytes) |
  |   e.g. "BLKC"    |   std::uint16_t    |    std::uint32_t     | SHA-256[0..3] (raw)|
  +------------------+--------------------+----------------------+--------------------+
  ```
  - Maximum payload size: 16 MB (`kMaxPayloadSize = 16 * 1024 * 1024`).
  - Checksum validation: First 4 bytes of `SHA-256(payload)`. Corrupt payloads are discarded immediately.
- **Message Types (`INetworkProtocol.hpp:47-76`)**:
  - Handshake: `kVersion` (`0x0001`), `kVerAck` (`0x0002`).
  - Keepalive: `kPing` (`0x0010`), `kPong` (`0x0011`).
  - Blocks: `kBlock` (`0x0020`), `kBlockHeader` (`0x0021`), `kGetBlocks` (`0x0022`), `kGetData` (`0x0023`), `kInvBlock` (`0x0024`), `kGetHeaders` (`0x0025`), `kHeaders` (`0x0026`).
  - Transactions: `kTx` (`0x0030`), `kInvTx` (`0x0031`), `kGetTx` (`0x0032`).
  - Discovery: `kGetAddr` (`0x0040`), `kAddr` (`0x0041`), `kReject` (`0x00F0`).
- **Concurrency & Strand Serialization**:
  - `AsioNetworkProtocol` distributes `ioc_.run()` across worker threads in `util::ThreadPool`.
  - Every connection is encapsulated in a `PeerSession` bound to an `asio::strand<asio::any_io_executor>` (`asio::make_strand(socket_.get_executor())`).
  - Read Loop (Proactor): `doReadHeader()` reads exactly 14 bytes, parses `WireHeader`, checks magic/size, then triggers `doReadPayload(length)`.
  - Write Queue: Outbound packets are serialized into `std::deque<ByteVec> write_queue_` guarded by the strand, preventing interleaved TCP socket writes.
- **Peer Management & IBD Sync**:
  - `PeerManager` tracks up to 125 active connections (`kMaxPeers = 125`). Manages persistent IP bans in `banlist.txt`.
  - `BlockSyncManager` synchronizes the blockchain in batches of 2,000 blocks (`kBatchSize = 2000`) with up to 16 in-flight header requests (`kMaxInflight = 16`).

---

#### 5.5.2 LevelDB Storage & State Persistence
- **Primary Source Files**:
  - Headers: `include/blockcore/storage/IStorageEngine.hpp`, `include/blockcore/storage/LevelDbStorage.hpp`
  - Implementation: `src/storage/LevelDbStorage.cpp`, `src/core/Chain.cpp`
- **Engine Configuration (`LevelDbStorage.cpp:79-98`)**:
  - Embedded Google LevelDB backend opened with:
    - `options.create_if_missing = true`
    - `options.compression = leveldb::kSnappyCompression`
    - `options.write_buffer_size = 64 * 1024 * 1024` (64 MB memtable buffer).
- **Binary Key-Prefix Schema (`LevelDbStorage.cpp:41-67`)**:
  - `'b' + Hash256` (33 bytes) $\rightarrow$ Serialized `Block` bytes.
  - `'h' + uint64_t LE` (9 bytes) $\rightarrow$ 32-byte block `Hash256`.
  - `'m' + string` $\rightarrow$ Node metadata (e.g., `'m' + "last_height"` stores 8-byte LE height).
  - `'u' + tx_hash + uint32_t LE index` (37 bytes) $\rightarrow$ Serialized `TxOutput` + 8-byte LE `BlockHeight` + 1-byte `is_coinbase` flag.
- **Atomic Commits & Reorg Rollback**:
  - State changes are committed atomically using `leveldb::WriteBatch` with synchronous writes (`sync = true`).
  - Incremental updates apply via `applyUtxoDiff(added, removed)`.
  - Startup loads the active UTXO map into memory via `loadUtxoSet()`, scanning all keys starting with `'u'`.
  - Reorganizations up to depth 100 (`kMaxReorgDepth = 100`) are handled via `std::deque<UndoBlock> undo_blocks_` in `core::Chain`, storing spent UTXOs and spent key images for atomic rollback.

---

#### 5.5.3 Proof-of-Work Consensus & Mining Engine
- **Primary Source Files**:
  - Headers: `include/blockcore/core/Block.hpp`, `include/blockcore/core/Miner.hpp`, `include/blockcore/mining/Miner.hpp`
  - Implementation: `src/core/Block.cpp`, `src/core/Miner.cpp`, `src/mining/Miner.cpp`, `src/core/Crypto.cpp`
- **88-Byte Block Header Specification (`Block.hpp:55-63`)**:
  ```cpp
  struct BlockHeader {
      BlockVersion     version{1};           // 4 bytes Little-Endian
      Hash256          prev_hash{};          // 32 bytes SHA-256
      Hash256          merkle_root{};        // 32 bytes Merkle Root
      Timestamp        timestamp{0};         // 8 bytes Little-Endian Unix seconds
      DifficultyTarget difficulty_target{0}; // 4 bytes Little-Endian compact nBits
      Nonce            nonce{0};             // 8 bytes Little-Endian
  };                                         // Total: Exactly 88 bytes
  ```
  - Block Hash: `crypto::doubleSha256(serialized_header)`.
- **Difficulty Retargeting**:
  - Compact nBits: 32-bit compact representation (exponent in byte 3, mantissa in bytes 0-2) expanded via `crypto::expandTarget(compact)` into a 256-bit unsigned target.
  - Difficulty Test: `crypto::meetsDifficulty(hash, target)` checks byte-by-byte whether `hash <= target`.
  - Retarget interval: 10 blocks (`kRetargetInterval = 10`), target spacing 10 seconds (`kTargetSpacing = 10s`). Retargeting clamps ratio between $0.25\times$ and $4.0\times$ expected timespan.
- **Miner Implementations**:
  - `core::Miner`: Background worker using `std::jthread`. Assembles block templates from mempool transactions and hashes nonces.
  - `mining::Miner`: Programmatic block generator creating BIP34-compliant coinbase transactions paying 1 BXC reward (`100,000,000` satoshis).
  - External RPC & Stratum: Node exposes `getminingwork` (returns block template) and `submitblock` (submits solved block). `scripts/stratum_proxy.py` maps Stratum v1 TCP to these RPC endpoints.

---

#### 5.5.4 JSON-RPC 2.0 API Server & Static Web Host
- **Primary Source Files**:
  - Header: `include/blockcore/rpc/RpcServer.hpp`
  - Implementation: `src/rpc/RpcServer.cpp`
- **Server Configuration**:
  - Built with `httplib::Server` (cpp-httplib) running inside a background `std::jthread`.
  - Default bind: `127.0.0.1:8332`.
  - Mounts static dashboard assets from `./web` to URL root `/`.
- **Security & CORS**:
  - HTTP Basic Auth enforced if `rpcuser` and `rpcpassword` are set in `Config` (returns `401 Unauthorized` with `WWW-Authenticate: Basic realm="BlockCore RPC"`).
  - Full CORS headers: `Access-Control-Allow-Origin: *`, `Access-Control-Allow-Methods: POST, OPTIONS`, `Access-Control-Allow-Headers: Content-Type, Authorization`.
- **Complete 16-Method Catalog**:
  1. `getblockchaininfo`: `[] -> {blocks: uint64, bestblockhash: hex}`.
  2. `getblock`: `[hash_hex] -> {hash, height, version, prev_hash, merkle_root, timestamp, difficulty, nonce, tx_count, txs}`.
  3. `gettransaction`: `[txid_hex] -> {hash, confirmations, vin, vout}`.
  4. `listunspent`: `[address] -> [{txid, vout, amount, scriptPubKey, confirmations}]`.
  5. `sendrawtransaction`: `[hex_string] -> txid_hex` (decodes, verifies, enters mempool, broadcasts inventory).
  6. `getpeerinfo`: `[] -> [{id, address}]`.
  7. `getnewaddress`: `["legacy"|"pqc"] -> base58_address`.
  8. `getbalance`: `[] -> string` (total wallet balance formatted with commas).
  9. `sendtoaddress`: `[address, amount_satoshis] -> txid_hex` (creates, signs, and broadcasts standard transaction).
  10. `generatetoaddress`: `[num_blocks, optional_address] -> [blockhash_hex]`.
  11. `addnode`: `["host:port"] -> true`.
  12. `getmempoolinfo`: `[] -> {size: count}`.
  13. `getminingwork`: `[reward_address] -> {version, prev_hash, merkle_root, timestamp, difficulty_target, transactions}`.
  14. `submitblock`: `[block_hex] -> true`.
  15. `getmnemonic`: `[] -> string` (returns 12 BIP39 words).
  16. `importmnemonic`: `[mnemonic_phrase] -> true` (restores wallet and writes `wallet.dat`).

---

#### 5.5.5 Post-Quantum Cryptography (NIST Dilithium2 via liboqs)
- **Primary Source Files**:
  - `include/blockcore/core/Crypto.hpp`, `src/core/Crypto.cpp`
  - `include/blockcore/core/Address.hpp`, `src/core/Address.cpp`
  - `include/blockcore/wallet/Wallet.hpp`, `src/wallet/Wallet.cpp`
- **Cryptographic Primitives**:
  - Leverages **liboqs** (`OQS_ENABLE_SIG_DILITHIUM ON`).
  - Algorithm: **Dilithium2** (NIST PQC Security Category 2, lattice-based Fiat-Shamir with Aborts).
- **Binary Key Dimensions & Wire Encodings (`Crypto.hpp:61-64`)**:
  - Scheme prefix byte: `SignatureScheme::DILITHIUM2 = 0x01` (versus `SECP256K1 = 0x00`).
  - **Public Key**: Exactly **1,313 bytes** (`0x01` + 1,312 bytes `OQS_SIG_dilithium_2_length_public_key`).
  - **Secret Key**: Exactly **2,529 bytes** (`0x01` + 2,528 bytes `OQS_SIG_dilithium_2_length_secret_key`).
  - **Signature**: Exactly **2,421 bytes** (`0x01` + 2,420 bytes `OQS_SIG_dilithium_2_length_signature`).
- **Address Format (`Address.hpp:15-18`)**:
  - `AddressType::LEGACY = 0x1B` (decimal 27) for ECDSA Secp256k1 addresses.
  - `AddressType::PQC = 0x1C` (decimal 28) for Dilithium2 Post-Quantum addresses.
  - Derived by hashing the 1,313-byte public key via `doubleSha256`, truncating to 20 bytes (`PubKeyHash`), and encoding with Base58Check (`[0x1C][20-byte hash][4-byte checksum]`).
- **Wallet Persistence**:
  - Because Dilithium2 lattice keys cannot be derived via Secp256k1 elliptic curve scalar multiplication (BIP32/44), they are generated as standalone keypairs in `standalone_keys_` and saved as `pqc_key=<hex_pubkey>:<hex_privkey>` in `wallet.dat`.

---

#### 5.5.6 RingCT Confidential Transactions (v3)
- **Primary Source Files**:
  - `include/blockcore/core/Types.hpp`
  - `include/blockcore/core/Transaction.hpp`, `src/core/Transaction.cpp`
  - `include/blockcore/core/Crypto.hpp`, `src/core/Crypto.cpp`
  - `include/blockcore/core/Chain.hpp`, `src/core/Chain.cpp`
  - `include/blockcore/wallet/WalletManager.hpp`, `src/wallet/WalletManager.cpp`
- **Transaction Version 3 Structure (`Transaction.hpp:38-75`)**:
  - When `tx_version >= 3`, privacy features activate:
  - **Inputs (`TxInput`)**:
    - `ring_outputs`: Vector of `TxOutPoint` candidate ring members (decoys + real UTXO).
    - `key_image`: 32-byte unique image $I = x \cdot H(P)$ preventing double-spending.
  - **Outputs (`TxOutput`)**:
    - `commitment`: 33-byte compressed EC Pedersen commitment ($C = r \cdot G + v \cdot H$, sign byte `0x02` + 32-byte X-coordinate).
    - `range_proof`: Variable-length Bulletproof (dummy proof length: 675 bytes in `Crypto.cpp:640`).
- **Double-Spend Prevention via Key Images**:
  - `Chain` maintains an in-memory hash set: `std::unordered_set<KeyImage, Hash256Hash> spent_key_images_`.
  - Transaction verification in `validateTransaction()`:
    ```cpp
    if (spent_key_images_.contains(*input.key_image)) {
        return makeError(ErrorCode::kInvalidTxInput, "Double spend detected (Key Image)");
    }
    ```
  - During block commitment, key images are inserted into `spent_key_images_` and recorded in `UndoBlock::spent_key_images` for reorg rollback.
- **Unmasked Fee Model**:
  - Transaction fees remain transparent (unmasked) so validators verify commitment balance without decrypting amounts:
    $$\sum C_{in} - \sum C_{out} - \text{Fee} \cdot H = 0$$

---

## 6. Complete Repository Directory Tree & File Catalog

```
BlockCore/
├── CMakeLists.txt                 # Root CMake manifest (enforces C++23, sanitizers, out-of-source)
├── Dockerfile                     # Multi-stage Docker build for C++ node daemon
├── docker-compose.yml             # Local 3-node P2P testnet deployment
├── ONBOARDING.md                  # This comprehensive developer onboarding guide
│
├── cmake/
│   ├── CompilerFlags.cmake        # Compiler standards (-std=c++23, MSVC /W4), warnings, LTO, coverage
│   └── Dependencies.cmake         # FetchContent declarations for 9 libraries + OpenSSL lookup
│
├── include/blockcore/             # Public C++ header files
│   ├── core/                      # Consensus, primitives, and ledger state
│   │   ├── Address.hpp            # Base58Check address formatting (Legacy 0x1B, PQC 0x1C)
│   │   ├── Base58.hpp             # Base58 encoding/decoding and checksums
│   │   ├── Block.hpp              # Block and 88-byte BlockHeader specifications
│   │   ├── BlockIndex.hpp         # Header index tree node
│   │   ├── BlockTree.hpp          # Block tree topology & best-chain tip tracker
│   │   ├── Chain.hpp              # Thread-safe ledger state machine (UTXO set, reorg, undo)
│   │   ├── Checkpoints.hpp        # Hardcoded checkpoint blocks for chain verification
│   │   ├── Crypto.hpp             # SHA-256, secp256k1, liboqs Dilithium2, Pedersen, RingCT
│   │   ├── Mempool.hpp            # Transaction memory pool with orphan tracking
│   │   ├── MerkleTree.hpp         # Binary SHA-256 Merkle root computation
│   │   ├── Miner.hpp              # In-process CPU Proof-of-Work miner header
│   │   ├── NetworkParams.hpp      # Mainnet, Testnet, and Regtest consensus definitions
│   │   ├── Result.hpp             # std::expected-style monadic error handling (Result<T>)
│   │   ├── Script.hpp             # Forth-like Bitcoin script interpreter (P2PKH, OP_CHECKSIG)
│   │   ├── Transaction.hpp        # v1 standard, v2 WASM, and v3 RingCT transactions
│   │   └── Types.hpp              # Type aliases (Hash256, ByteVec, Amount, PedersenCommitment)
│   ├── mining/
│   │   └── Miner.hpp              # Programmatic block generator & BIP34 coinbase creator
│   ├── net/                       # Standalone Asio P2P networking layer
│   │   ├── AsioNetworkProtocol.hpp# Network manager facade coordinating thread pool
│   │   ├── BlockSyncManager.hpp   # Initial Block Download (IBD) batch orchestrator
│   │   ├── INetworkProtocol.hpp   # Abstract interface for P2P networking & message types
│   │   ├── MessageDispatcher.hpp  # Routes binary WirePackets to chain/mempool/sync
│   │   ├── PeerManager.hpp        # Peer registry, banlist management, address discovery
│   │   ├── PeerServer.hpp         # TCP acceptor and inbound connection listener
│   │   ├── PeerSession.hpp        # Per-socket asynchronous reader/writer with strand
│   │   └── WireProtocol.hpp       # Binary framing (14-byte WireHeader, magic, checksum)
│   ├── rpc/
│   │   └── RpcServer.hpp          # JSON-RPC 2.0 HTTP server (cpp-httplib)
│   ├── storage/                   # Persistence engine abstractions
│   │   ├── IStorageEngine.hpp     # Abstract persistence interface (blocks, UTXOs, metadata)
│   │   ├── LevelDbStorage.hpp     # Google LevelDB production storage backend
│   │   └── MemoryStorage.hpp      # Fast in-memory storage mock for unit tests
│   ├── util/                      # Cross-cutting infrastructure utilities
│   │   ├── BoundedQueue.hpp       # Thread-safe bounded MPMC queue
│   │   ├── Config.hpp             # INI-style blockcore.conf reader with CLI overrides
│   │   ├── Logger.hpp             # High-performance spdlog rotating file & console logger
│   │   └── ThreadPool.hpp         # Worker thread pool with task queues
│   ├── vm/
│   │   └── WasmHost.hpp           # WebAssembly smart contract execution host (wasm3)
│   └── wallet/                    # HD key management & privacy wallet
│       ├── BIP32.hpp              # Hierarchical Deterministic key derivation
│       ├── BIP39.hpp              # Mnemonic generator and PBKDF2 seed derivation
│       ├── Wallet.hpp             # HD Wallet (BIP44 legacy keys + standalone PQC keys)
│       └── WalletManager.hpp      # UTXO tracker, transaction creator, RingCT builder
│
├── src/                           # Implementation source files (.cpp)
│   ├── cli/                       # Command-line executables
│   │   ├── CMakeLists.txt         # Target definitions for node, cli, and mine_genesis
│   │   ├── cli_main.cpp           # blockcore_cli RPC client & offline wallet tool
│   │   ├── main.cpp               # blockcore_node daemon entry point
│   │   └── mine_genesis.cpp       # Standalone genesis block mining tool
│   ├── core/                      # Consensus & ledger implementations
│   │   ├── Address.cpp            # Base58Check address formatting & hashing
│   │   ├── Base58.cpp             # Base58 encode/decode
│   │   ├── Block.cpp              # Header serialization & block validation
│   │   ├── BlockTree.cpp          # Block header tree traversal
│   │   ├── Chain.cpp              # Ledger state machine, UTXO diffs, PoW validation
│   │   ├── Crypto.cpp             # SHA-256, secp256k1, liboqs Dilithium2, Pedersen stubs
│   │   ├── Mempool.cpp            # Mempool admission & double-spend checks
│   │   ├── MerkleTree.cpp         # Merkle tree root computation
│   │   ├── Miner.cpp              # In-process CPU PoW hashing loop
│   │   ├── NetworkParams.cpp      # Network parameter singletons (Mainnet, Testnet, Regtest)
│   │   ├── Script.cpp             # Script interpreter execution
│   │   ├── SerializationUtils.hpp # CompactSize and Little-Endian serialization helpers
│   │   └── Transaction.cpp        # v1, v2, v3 transaction serialization & deserialization
│   ├── mining/
│   │   └── Miner.cpp              # Programmatic block generator & coinbase creator
│   ├── net/                       # P2P networking implementations
│   │   ├── AsioNetworkProtocol.cpp# Asio network protocol lifecycle & thread pool dispatch
│   │   ├── BlockSyncManager.cpp   # Batch block synchronization logic
│   │   ├── MessageDispatcher.cpp  # Packet routing logic
│   │   ├── PeerClient.cpp         # Outbound TCP client connection handler
│   │   ├── PeerManager.cpp        # Active peer tracking, discovery, banlist IO
│   │   ├── PeerServer.cpp         # Inbound TCP listener
│   │   ├── PeerSession.cpp        # Socket read loop, 14-byte framing, write queue
│   │   └── WireProtocol.cpp       # Packet serialization and SHA-256 checksums
│   ├── rpc/
│   │   └── RpcServer.cpp          # JSON-RPC 2.0 handlers & static web dashboard server
│   ├── storage/                   # Storage implementations
│   │   ├── BinaryBlockStorage.cpp # Append-only binary WAL storage
│   │   ├── LevelDbStorage.cpp     # LevelDB backend with atomic write batches
│   │   ├── MemoryStorage.cpp      # In-memory storage mock
│   │   └── StorageFactory.cpp     # Backend instantiation factory
│   ├── util/                      # Utilities
│   │   ├── Config.cpp             # Configuration loader & overrides
│   │   ├── Logger.cpp             # spdlog initialization & pattern setup
│   │   └── ThreadPool.cpp         # Thread pool worker threads
│   ├── vm/
│   │   └── WasmHost.cpp           # wasm3 interpreter bindings
│   └── wallet/                    # Key management & wallet implementations
│       ├── BIP32.cpp              # HD key derivation logic
│       ├── BIP39.cpp              # BIP39 wordlist lookup & mnemonic generation
│       ├── BIP39Wordlist.hpp      # 2048 English wordlist array
│       ├── Wallet.cpp             # Wallet file persistence, key generation
│       └── WalletManager.cpp      # UTXO tracking, standard & RingCT tx creation
│
├── tests/                         # Unit tests (20 GoogleTest test suites)
│   ├── CMakeLists.txt             # GTest discovery and test registration
│   ├── core/                      # Tests for block, chain, crypto, mempool, merkle, tx
│   ├── net/                       # Tests for wire protocol, session, peer manager, sync
│   ├── storage/                   # Tests for binary, leveldb, memory storage backends
│   ├── util/                      # Tests for logger, thread pool
│   └── wallet/                    # Tests for wallet and wallet manager
│
├── wallet-ui/                     # Next.js 16 + React 19 + Tauri v2 Wallet Application
│   ├── package.json               # Frontend dependencies (@tauri-apps/cli, next 16, react 19)
│   ├── next.config.ts             # Next.js config enabling static HTML export (output: 'export')
│   ├── tsconfig.json              # TypeScript 5 compiler options & path mappings (@/*)
│   ├── eslint.config.mjs          # Flat ESLint 9 configuration
│   ├── public/                    # Static SVG assets & icons
│   ├── src/                       # Frontend source code
│   │   └── app/
│   │       ├── api.ts             # JSON-RPC 2.0 client (rpcCall, getRpcUrl, setCustomRpcUrl)
│   │       ├── layout.tsx         # Root layout with metadata and fonts
│   │       ├── page.tsx           # Full wallet UI (Dashboard, Send, Receive, Coin Control)
│   │       ├── globals.css        # Glassmorphic dark mode stylesheet
│   │       └── page.module.css    # CSS module styles
│   └── src-tauri/                 # Tauri v2 native desktop wrapper
│       ├── Cargo.toml             # Rust dependencies (tauri 2.11.3, tauri-plugin-log)
│       ├── tauri.conf.json        # Tauri configuration (bundle, window dimensions, frontendDist)
│       ├── build.rs               # Tauri build script
│       ├── capabilities/
│       │   └── default.json       # Security permission manifest (core:default)
│       ├── icons/                 # Application icon bundle (.ico, .icns, .png)
│       └── src/
│           ├── main.rs            # Windows entry point disabling console in release
│           └── lib.rs             # Tauri lifecycle manager & C++ node daemon supervisor
│
├── deploy/                        # Production deployment manifests
│   ├── Dockerfile.node            # Production multi-stage Dockerfile for C++ node daemon
│   ├── Dockerfile.wallet          # Multi-stage Dockerfile for wallet UI (Node -> Nginx Alpine)
│   ├── docker-compose.prod.yml    # Full production stack (Node + Nginx Reverse Proxy + Cloudflare)
│   ├── blockcore.conf.template    # Production configuration file template
│   ├── nginx.conf                 # Production Nginx reverse proxy with rate limiting & CORS
│   ├── cloudflared.yml.template   # Cloudflare Zero Trust tunnel configuration
│   └── .env.example               # Environment variables template
│
├── scripts/                       # DevOps & external mining scripts
│   ├── dry_run_validation.sh      # Bash dry-run deployment validation
│   ├── dry_run_validation.ps1     # PowerShell dry-run deployment validation
│   ├── health_check.sh            # JSON-RPC health probe & monitoring script
│   ├── health_check.ps1           # PowerShell health probe
│   ├── external_miner.py          # Standalone Python CPU miner via RPC getminingwork
│   ├── stratum_proxy.py           # Stratum v1 TCP proxy (port 3333) for external miners
│   └── stratum_miner.py           # Stratum test client
│
├── web/                           # Embedded Web GUI static assets (served by blockcore_node)
│   ├── index.html                 # Lightweight node dashboard HTML
│   ├── app.js                     # Dashboard RPC query logic
│   └── styles.css                 # Dashboard CSS
│
└── docs/                          # Architecture & Operations documentation
    ├── DEPLOYMENT_GUIDE.md        # Comprehensive cloud deployment runbook
    └── SCALING_ROADMAP.md         # Layer-1 scaling architecture
```

---

## 7. Developer Runbook, Troubleshooting & FAQs

### Common Issues & Solutions

#### Q1: CMake fails on Windows: "Cannot find OpenSSL"
**Cause**: `cmake/Dependencies.cmake:14-27` defaults to looking for OpenSSL in `C:/Program Files/OpenSSL-Win64`.
**Solution**: If OpenSSL is installed in a custom location, explicitly pass `-DOPENSSL_ROOT_DIR`:
```powershell
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DOPENSSL_ROOT_DIR="D:\Custom\OpenSSL"
```

#### Q2: Desktop wallet shows "Offline" even when launched via `npm run tauri dev`
**Cause**: `wallet-ui/src-tauri/src/lib.rs` executes `std::process::Command::new("../../build/src/cli/Debug/blockcore_node.exe")`.
- If you built the C++ node in **Release** mode (`build/src/cli/Release/blockcore_node.exe`), or with **Ninja** (`build/src/cli/blockcore_node.exe`), the path will not match.
- On Linux or macOS, the binary has no `.exe` extension.
**Solution**:
1. Copy or symlink your built node binary to `build/src/cli/Debug/blockcore_node.exe`, OR
2. Launch `blockcore_node` manually in a separate terminal before launching the wallet:
   ```powershell
   ./build/src/cli/blockcore_node.exe
   ```
   The UI will connect to the running node on `http://127.0.0.1:8332`.

#### Q3: Web browser blocks RPC requests with CORS or Mixed Content errors
**Cause**: When accessing `wallet-ui` over HTTPS (e.g. `https://wallet.mydomain.com`), modern browsers block plaintext HTTP calls to `http://127.0.0.1:8332`.
**Solution**:
- In production, deploy the wallet with the provided Nginx reverse proxy (`deploy/nginx.conf`) and keep the default relative endpoint `/rpc`. Nginx terminates SSL and proxies requests locally to the node.
- In local development, access the wallet over HTTP (`http://localhost:3000`).

#### Q4: How do I completely wipe and reset local blockchain data?
**Solution**:
Stop the node process and delete the data directory:
```powershell
# Windows PowerShell
Remove-Item -Recurse -Force ./data

# Linux / macOS
rm -rf ./data
```
Upon restart, `blockcore_node` will recreate `data/`, generate genesis block #0, and re-initialize `wallet.dat`.

#### Q5: Why is transaction history empty in the UI after sending funds?
**Explanation**:
The C++ JSON-RPC server currently implements `gettransaction` (which inspects the mempool), but does not yet index historical confirmed transactions into a dedicated `gettxhistory` RPC endpoint (`wallet-ui/src/app/page.tsx:59`). Confirmed balances and individual unspent outputs are accurately queried via `getbalance` and `listunspent`.

#### Q6: Port discrepancy between Docker and Native binaries
**Note**: Native `blockcore_node` defaults to P2P port `8333` and RPC port `8332` (`NetworkParams.cpp:34`). The Docker deployment (`Dockerfile.node`, `deploy/blockcore.conf.template`) maps P2P port `9333` to prevent host port collisions. Always verify your `port` setting in `blockcore.conf` when connecting multi-node clusters.

---

*BlockCore Developer Onboarding Guide — Built for high-performance, quantum-resistant, confidential decentralized systems.*
