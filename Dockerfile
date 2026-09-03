# ==============================================================================
# BlockCore — Multi-Stage Dockerfile
# Stages: builder → test → runtime
# ==============================================================================

# ──────────────────────────────────────────────────────────────────────────────
# Stage 1: BUILDER — Compile the project with all dependencies
# ──────────────────────────────────────────────────────────────────────────────
FROM ubuntu:24.04 AS builder

LABEL maintainer="BlockCore Team"
LABEL stage="builder"

ENV DEBIAN_FRONTEND=noninteractive
ENV TZ=UTC

# Install build toolchain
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

# Set GCC 13 as default
RUN update-alternatives --install /usr/bin/g++ g++ /usr/bin/g++-13 100 \
    && update-alternatives --install /usr/bin/gcc gcc /usr/bin/gcc-13 100

WORKDIR /blockcore

# Copy only CMake files first (layer caching for dependency fetching)
COPY CMakeLists.txt ./
COPY cmake/ cmake/

# Create minimal source stubs so CMake configure + FetchContent can run
# (actual sources are copied in the next step)
RUN mkdir -p src/util src/core src/storage src/net src/cli tests \
    && mkdir -p include/blockcore/{core,net,storage,util} \
    && mkdir -p tests/{core,net,storage,util}

# Copy full source tree
COPY include/ include/
COPY src/ src/
COPY tests/ tests/

# Configure and build (Release mode, all tests enabled)
RUN cmake -B build \
    -G Ninja \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_CXX_COMPILER=g++-13 \
    -DBLOCKCORE_BUILD_TESTS=ON \
    -DBLOCKCORE_BUILD_CLI=ON \
    -DBLOCKCORE_ENABLE_LTO=ON \
    && cmake --build build --parallel $(nproc)

# ──────────────────────────────────────────────────────────────────────────────
# Stage 2: TEST — Run the full test suite
# ──────────────────────────────────────────────────────────────────────────────
FROM builder AS test

LABEL stage="test"

WORKDIR /blockcore/build

# Run all tests with verbose output and fail on any test failure
RUN ctest --output-on-failure --parallel $(nproc) --timeout 60

# ──────────────────────────────────────────────────────────────────────────────
# Stage 3: RUNTIME — Minimal production image
# ──────────────────────────────────────────────────────────────────────────────
FROM ubuntu:24.04 AS runtime

LABEL maintainer="BlockCore Team"
LABEL stage="runtime"
LABEL description="BlockCore P2P Blockchain Node — Production Runtime"

ENV DEBIAN_FRONTEND=noninteractive

# Install only runtime dependencies (no compiler toolchain)
RUN apt-get update && apt-get install -y --no-install-recommends \
    libssl3t64 \
    ca-certificates \
    && rm -rf /var/lib/apt/lists/* \
    && groupadd -r blockcore \
    && useradd -r -g blockcore -m -d /home/blockcore -s /sbin/nologin blockcore

# Copy the compiled binary from the builder stage
COPY --from=builder /blockcore/build/src/cli/blockcore_node /usr/local/bin/blockcore_node

# Create data directories with proper ownership
RUN mkdir -p /data/blockcore/chain \
    && mkdir -p /data/blockcore/logs \
    && mkdir -p /data/blockcore/config \
    && chown -R blockcore:blockcore /data/blockcore

# Drop to non-root user
USER blockcore
WORKDIR /home/blockcore

# Expose P2P port and RPC port
EXPOSE 9333 9332

# Health check: verify the node binary is responsive
HEALTHCHECK --interval=30s --timeout=5s --retries=3 --start-period=10s \
    CMD blockcore_node --health-check || exit 1

# Default entrypoint
ENTRYPOINT ["blockcore_node"]
CMD ["--data-dir=/data/blockcore", "--log-dir=/data/blockcore/logs"]
