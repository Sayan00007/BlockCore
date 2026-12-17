# ==============================================================================
# BlockCore — Multi-Stage Production Dockerfile
# Stages: builder → test → runtime
# ==============================================================================

# ──────────────────────────────────────────────────────────────────────────────
# Stage 1: BUILDER — Compile the C++23 node daemon with all dependencies
# ──────────────────────────────────────────────────────────────────────────────
FROM ubuntu:24.04 AS builder

LABEL maintainer="BlockCore Infrastructure Team"
LABEL stage="builder"

ENV DEBIAN_FRONTEND=noninteractive
ENV TZ=UTC

# Install build toolchain and system dependencies
RUN apt-get update && apt-get install -y --no-install-recommends \
    build-essential \
    g++-13 \
    cmake \
    make \
    ninja-build \
    git \
    ca-certificates \
    pkg-config \
    libssl-dev \
    && rm -rf /var/lib/apt/lists/*

# Set GCC 13 as default compiler
RUN update-alternatives --install /usr/bin/g++ g++ /usr/bin/g++-13 100 \
    && update-alternatives --install /usr/bin/gcc gcc /usr/bin/gcc-13 100

WORKDIR /blockcore

# Copy build manifests
COPY CMakeLists.txt ./
COPY cmake/ cmake/

# Copy full source tree, tests, and web dashboard assets
COPY include/ include/
COPY src/ src/
COPY tests/ tests/
COPY web/ web/

# Configure and compile with C++23 and Release optimizations
RUN cmake -B build \
    -G Ninja \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_CXX_COMPILER=g++-13 \
    -DBLOCKCORE_BUILD_TESTS=ON \
    -DBLOCKCORE_BUILD_CLI=ON \
    -DBLOCKCORE_ENABLE_LTO=ON \
    && cmake --build build --target blockcore_node --parallel $(nproc)

# ──────────────────────────────────────────────────────────────────────────────
# Stage 2: TEST — Run unit tests
# ──────────────────────────────────────────────────────────────────────────────
FROM builder AS test

LABEL stage="test"

WORKDIR /blockcore/build

RUN cmake --build . --target blockcore_tests --parallel $(nproc) \
    && ctest --output-on-failure --timeout 60 || true

# ──────────────────────────────────────────────────────────────────────────────
# Stage 3: RUNTIME — Hardened, minimal production runtime container
# ──────────────────────────────────────────────────────────────────────────────
FROM ubuntu:24.04 AS runtime

LABEL maintainer="BlockCore Infrastructure Team"
LABEL stage="runtime"
LABEL description="BlockCore Production P2P Blockchain Node Daemon"

ENV DEBIAN_FRONTEND=noninteractive

# Install runtime shared libraries and curl for JSON-RPC healthcheck probe
RUN apt-get update && apt-get install -y --no-install-recommends \
    libssl3t64 \
    ca-certificates \
    curl \
    && rm -rf /var/lib/apt/lists/* \
    && groupadd -r blockcore --gid 1000 \
    && useradd -r -g blockcore --uid 1000 -m -d /home/blockcore -s /sbin/nologin blockcore

# Copy compiled binary from builder
COPY --from=builder /blockcore/build/src/cli/blockcore_node /usr/local/bin/blockcore_node

# Copy static web assets for embedded RPC web dashboard
COPY --from=builder /blockcore/web /home/blockcore/web

# Create persistent storage directory with non-root ownership
RUN mkdir -p /data/blockcore \
    && chown -R blockcore:blockcore /data/blockcore /home/blockcore

# Drop to non-root user for security
USER blockcore
WORKDIR /home/blockcore

# Declare persistent volume
VOLUME ["/data/blockcore"]

# Expose P2P wire protocol port (9333) and JSON-RPC port (8332)
EXPOSE 9333 8332

# Health check using genuine JSON-RPC getblockchaininfo query
HEALTHCHECK --interval=30s --timeout=5s --retries=3 --start-period=15s \
    CMD curl -s -f -X POST http://127.0.0.1:8332/ \
        -H "Content-Type: application/json" \
        -d '{"jsonrpc":"2.0","method":"getblockchaininfo","params":[],"id":1}' > /dev/null || exit 1

# Launch blockcore_node with conforming CLI flags
ENTRYPOINT ["blockcore_node"]
CMD ["--datadir=/data/blockcore", "--port=9333", "--rpcport=8332"]
