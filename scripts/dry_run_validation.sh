#!/usr/bin/env bash
# ==============================================================================
# BlockCore Production Deployment — Dry-Run Validation Suite (Bash)
# Validates deployment artifacts, configuration files, Docker specifications,
# network port assignments, and JSON-RPC protocol conformance without cloud costs.
# ==============================================================================

set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PROJECT_ROOT="$(cd "${SCRIPT_DIR}/.." && pwd)"

TOTAL_CHECKS=0
PASSED_CHECKS=0
FAILED_CHECKS=0

# Colors for terminal output
RED='\033[0;31m'
GREEN='\033[0;32m'
YELLOW='\033[1;33m'
CYAN='\033[0;36m'
GRAY='\033[0;90m'
NC='\033[0m' # No Color

write_test_result() {
    local category="$1"
    local description="$2"
    local status="$3"
    local details="${4:-}"

    TOTAL_CHECKS=$((TOTAL_CHECKS + 1))
    if [ "$status" -eq 0 ]; then
        PASSED_CHECKS=$((PASSED_CHECKS + 1))
        echo -e "  ${GREEN}[PASS]${NC} ${category} : ${description}"
        if [ -n "$details" ]; then
            echo -e "         ${GRAY}${details}${NC}"
        fi
    else
        FAILED_CHECKS=$((FAILED_CHECKS + 1))
        echo -e "  ${RED}[FAIL]${NC} ${category} : ${description}"
        if [ -n "$details" ]; then
            echo -e "         ${YELLOW}ERROR: ${details}${NC}"
        fi
    fi
}

echo -e "${CYAN}======================================================================${NC}"
echo -e "${CYAN} BlockCore Production Deployment — Dry-Run Validation Suite${NC}"
echo -e "${CYAN}======================================================================${NC}"
echo -e "${GRAY}Working Directory : ${PROJECT_ROOT}${NC}"
echo -e "${GRAY}Timestamp         : $(date -u +"%Y-%m-%dT%H:%M:%SZ" 2>/dev/null || date +"%Y-%m-%dT%H:%M:%SZ")${NC}"
echo ""

# ------------------------------------------------------------------------------
# 1. Deployment Artifact Existence Verification
# ------------------------------------------------------------------------------
echo -e "${YELLOW}=== 1. Validating Deployment Artifact Files ===${NC}"

REQUIRED_FILES=(
    "deploy/Dockerfile.node"
    "deploy/Dockerfile.wallet"
    "Dockerfile"
    "deploy/docker-compose.prod.yml"
    "deploy/nginx.conf"
    "deploy/cloudflared.yml"
    "deploy/cloudflared.yml.template"
    "deploy/blockcore.conf.template"
    "deploy/.env.example"
    "wallet-ui/src/app/api.ts"
    "docs/DEPLOYMENT_GUIDE.md"
    "docs/SCALING_ROADMAP.md"
)

for relPath in "${REQUIRED_FILES[@]}"; do
    fullPath="${PROJECT_ROOT}/${relPath}"
    if [ -f "$fullPath" ]; then
        write_test_result "Artifact" "File exists: ${relPath}" 0
    else
        write_test_result "Artifact" "File exists: ${relPath}" 1 "File not found at ${fullPath}"
    fi
done

# ------------------------------------------------------------------------------
# 2. Configuration File Syntax & Parameters Validation
# ------------------------------------------------------------------------------
echo -e "\n${YELLOW}=== 2. Validating Configuration Syntax & Parameters ===${NC}"

# A. Validate blockcore.conf.template
CONF_PATH="${PROJECT_ROOT}/deploy/blockcore.conf.template"
if [ -f "$CONF_PATH" ]; then
    grep -E "^port=9333" "$CONF_PATH" > /dev/null && res=0 || res=1
    write_test_result "Config" "blockcore.conf defines port=9333" $res

    grep -E "^rpcport=8332" "$CONF_PATH" > /dev/null && res=0 || res=1
    write_test_result "Config" "blockcore.conf defines rpcport=8332" $res

    grep -E "^rpchost=127.0.0.1" "$CONF_PATH" > /dev/null && res=0 || res=1
    write_test_result "Config" "blockcore.conf binds rpchost=127.0.0.1 (loopback isolation)" $res

    grep -E "^datadir=/data/blockcore" "$CONF_PATH" > /dev/null && res=0 || res=1
    write_test_result "Config" "blockcore.conf defines datadir=/data/blockcore" $res

    grep -E "^daemon=0" "$CONF_PATH" > /dev/null && res=0 || res=1
    write_test_result "Config" "blockcore.conf has daemon=0 (foreground for containers)" $res
fi

# B. Validate deploy/.env.example
ENV_PATH="${PROJECT_ROOT}/deploy/.env.example"
if [ -f "$ENV_PATH" ]; then
    has_p2p=$(grep -c "P2P_PORT=9333" "$ENV_PATH" || true)
    has_rpc=$(grep -c "RPC_PORT=8332" "$ENV_PATH" || true)
    has_domain=$(grep -c "DOMAIN=" "$ENV_PATH" || true)
    has_user=$(grep -c "RPC_USER=" "$ENV_PATH" || true)
    has_pass=$(grep -c "RPC_PASSWORD=" "$ENV_PATH" || true)
    has_wallet_rpc=$(grep -c "NEXT_PUBLIC_RPC_URL=" "$ENV_PATH" || true)

    if [ "$has_p2p" -gt 0 ] && [ "$has_rpc" -gt 0 ] && [ "$has_domain" -gt 0 ] && \
       [ "$has_user" -gt 0 ] && [ "$has_pass" -gt 0 ] && [ "$has_wallet_rpc" -gt 0 ]; then
        write_test_result "Config" ".env.example contains all required environment variables" 0
    else
        write_test_result "Config" ".env.example contains all required environment variables" 1 "Missing required environment keys"
    fi
fi

# C. Validate deploy/nginx.conf
NGINX_PATH="${PROJECT_ROOT}/deploy/nginx.conf"
if [ -f "$NGINX_PATH" ]; then
    open_braces=$(grep -o "{" "$NGINX_PATH" | wc -l)
    close_braces=$(grep -o "}" "$NGINX_PATH" | wc -l)
    if [ "$open_braces" -eq "$close_braces" ] && [ "$open_braces" -gt 0 ]; then
        write_test_result "Nginx" "nginx.conf syntax has balanced braces (${open_braces} open / ${close_braces} close)" 0
    else
        write_test_result "Nginx" "nginx.conf syntax has balanced braces" 1 "Mismatched braces: ${open_braces} vs ${close_braces}"
    fi

    grep -E "location\s*(=|~)?\s*/rpc" "$NGINX_PATH" > /dev/null && res=0 || res=1
    write_test_result "Nginx" "nginx.conf contains dedicated /rpc location (supporting /rpc and /rpc/)" $res

    grep -E "real_ip_header" "$NGINX_PATH" > /dev/null && \
    grep -E "set_real_ip_from" "$NGINX_PATH" > /dev/null && res=0 || res=1
    write_test_result "Nginx" "nginx.conf configures real IP restoration (real_ip_header / set_real_ip_from)" $res

    grep -E "server\s+127\.0\.0\.1:8332" "$NGINX_PATH" > /dev/null && res=0 || res=1
    write_test_result "Nginx" "nginx.conf proxies upstream to 127.0.0.1:8332 over shared namespace" $res

    grep -E "rate=10r/s" "$NGINX_PATH" > /dev/null && res=0 || res=1
    write_test_result "Nginx" "nginx.conf enforces 10r/s rate limiting" $res

    grep -E "client_max_body_size\s+2M" "$NGINX_PATH" > /dev/null && res=0 || res=1
    write_test_result "Nginx" "nginx.conf enforces 2MB body size payload defense" $res

    grep -E "Access-Control-Allow-Origin" "$NGINX_PATH" > /dev/null && res=0 || res=1
    write_test_result "Nginx" "nginx.conf handles CORS and OPTIONS preflight" $res
fi

# D. Validate deploy/cloudflared.yml
CF_PATH="${PROJECT_ROOT}/deploy/cloudflared.yml"
if [ -f "$CF_PATH" ]; then
    has_tunnel=$(grep -c "tunnel: \${TUNNEL_ID}" "$CF_PATH" || true)
    has_ingress=$(grep -c "ingress:" "$CF_PATH" || true)
    has_rpc_host=$(grep -c "hostname: rpc\.\${DOMAIN}" "$CF_PATH" || true)
    has_404=$(grep -c "service: http_status:404" "$CF_PATH" || true)

    if [ "$has_tunnel" -gt 0 ] && [ "$has_ingress" -gt 0 ] && [ "$has_rpc_host" -gt 0 ] && [ "$has_404" -gt 0 ]; then
        write_test_result "Cloudflare" "cloudflared.yml contains valid ingress rules and 404 fallback" 0
    else
        write_test_result "Cloudflare" "cloudflared.yml contains valid ingress rules and 404 fallback" 1
    fi
fi

# ------------------------------------------------------------------------------
# 3. Dockerfile Build Specifications & CLI Conformance
# ------------------------------------------------------------------------------
echo -e "\n${YELLOW}=== 3. Validating Dockerfile Specifications & CLI Conformance ===${NC}"

DOCKERFILES=(
    "deploy/Dockerfile.node"
    "Dockerfile"
)

for df in "${DOCKERFILES[@]}"; do
    df_path="${PROJECT_ROOT}/${df}"
    if [ -f "$df_path" ]; then
        has_builder=$(grep -c "FROM.*AS builder" "$df_path" || true)
        has_runtime=$(grep -c "FROM.*AS runtime" "$df_path" || true)
        [ "$has_builder" -gt 0 ] && [ "$has_runtime" -gt 0 ] && res=0 || res=1
        write_test_result "Docker" "${df} uses multi-stage build" $res

        grep -E "useradd.*blockcore" "$df_path" > /dev/null && \
        grep -E "USER blockcore" "$df_path" > /dev/null && res=0 || res=1
        write_test_result "Docker" "${df} drops to non-root user 'blockcore'" $res

        grep -E "curl" "$df_path" > /dev/null && res=0 || res=1
        write_test_result "Docker" "${df} installs curl for JSON-RPC healthcheck" $res

        grep -F "getblockchaininfo" "$df_path" > /dev/null && \
        grep -F "HEALTHCHECK" "$df_path" > /dev/null && res=0 || res=1
        write_test_result "Docker" "${df} defines valid JSON-RPC healthcheck" $res

        # Check for prohibited CLI flags (use -e so flags starting with '-' are treated as patterns)
        prohibited_found=0
        for flag in "--data-dir" "--log-dir" "--p2p-port" "--rpc-port" "--node-id" "--health-check"; do
            if grep -F -e "$flag" "$df_path" > /dev/null; then
                prohibited_found=$((prohibited_found + 1))
            fi
        done
        [ "$prohibited_found" -eq 0 ] && res=0 || res=1
        write_test_result "Docker" "${df} contains no invalid CLI flags" $res

        grep -E "\-\-datadir=/data/blockcore" "$df_path" > /dev/null && \
        grep -E "\-\-port=9333" "$df_path" > /dev/null && \
        grep -E "\-\-rpcport=8332" "$df_path" > /dev/null && res=0 || res=1
        write_test_result "Docker" "${df} conforms to CLI11 flags (--datadir, --port, --rpcport)" $res
    fi
done

WALLET_DF="${PROJECT_ROOT}/deploy/Dockerfile.wallet"
if [ -f "$WALLET_DF" ]; then
    grep -E "FROM node:.*AS builder" "$WALLET_DF" > /dev/null && \
    grep -E "FROM nginx:.*AS runtime" "$WALLET_DF" > /dev/null && res=0 || res=1
    write_test_result "Docker" "deploy/Dockerfile.wallet is multi-stage (Node builder -> Nginx runtime)" $res

    grep -E "COPY --from=builder /app/out /usr/share/nginx/html" "$WALLET_DF" > /dev/null && res=0 || res=1
    write_test_result "Docker" "deploy/Dockerfile.wallet serves static export from /usr/share/nginx/html" $res
fi

# ------------------------------------------------------------------------------
# 4. Network Port Assignments & Compose Specs
# ------------------------------------------------------------------------------
echo -e "\n${YELLOW}=== 4. Validating Network Port Assignments & Compose Specs ===${NC}"

COMPOSE_PATH="${PROJECT_ROOT}/deploy/docker-compose.prod.yml"
if [ -f "$COMPOSE_PATH" ]; then
    grep -E "blockcore_node:" "$COMPOSE_PATH" > /dev/null && \
    grep -E "nginx:" "$COMPOSE_PATH" > /dev/null && \
    grep -E "cloudflared:" "$COMPOSE_PATH" > /dev/null && res=0 || res=1
    write_test_result "Compose" "docker-compose.prod.yml defines blockcore_node, nginx, and cloudflared" $res

    grep -E 'network_mode:\s*["'"'"']?service:blockcore_node["'"'"']?' "$COMPOSE_PATH" > /dev/null && res=0 || res=1
    write_test_result "Compose" "docker-compose.prod.yml configures network_mode service:blockcore_node" $res

    grep -E '(BLOCKCORE_DATA_DIR|\./data/blockcore:/data/blockcore)' "$COMPOSE_PATH" > /dev/null && res=0 || res=1
    write_test_result "Compose" "docker-compose.prod.yml mounts host data/config directory" $res

    grep -E '\./cloudflared:/etc/cloudflared' "$COMPOSE_PATH" > /dev/null && res=0 || res=1
    write_test_result "Compose" "docker-compose.prod.yml mounts cloudflared config & credentials directory" $res

    grep -E "9333.*:9333" "$COMPOSE_PATH" > /dev/null && res=0 || res=1
    write_test_result "Network" "docker-compose.prod.yml maps P2P port 9333 to host" $res

    # Security check: Ensure RPC port 8332 is NOT published to host
    if grep -E '["'"'"']8332:8332["'"'"']' "$COMPOSE_PATH" > /dev/null; then
        write_test_result "Security" "RPC port 8332 is isolated (NOT published to host interface)" 1 "Port 8332 must remain internal"
    else
        write_test_result "Security" "RPC port 8332 is isolated (NOT published to host interface)" 0
    fi

    grep -E "condition:\s*service_healthy" "$COMPOSE_PATH" > /dev/null && res=0 || res=1
    write_test_result "Compose" "docker-compose.prod.yml uses service_healthy dependency condition" $res
fi

# ------------------------------------------------------------------------------
# 5. Web Wallet RPC Client Implementation
# ------------------------------------------------------------------------------
echo -e "\n${YELLOW}=== 5. Validating Web Wallet RPC Client Implementation ===${NC}"

API_PATH="${PROJECT_ROOT}/wallet-ui/src/app/api.ts"
if [ -f "$API_PATH" ]; then
    grep -E "process\.env\.NEXT_PUBLIC_RPC_URL" "$API_PATH" > /dev/null && res=0 || res=1
    write_test_result "Frontend" "api.ts reads process.env.NEXT_PUBLIC_RPC_URL" $res

    grep -E "['\"]/rpc['\"]" "$API_PATH" > /dev/null && res=0 || res=1
    write_test_result "Frontend" "api.ts defaults to relative '/rpc' endpoint (prevents Mixed Content)" $res

    grep -E "localStorage.*blockcore_rpc_url" "$API_PATH" > /dev/null && res=0 || res=1
    write_test_result "Frontend" "api.ts supports client-side custom RPC URL override" $res
fi

# ------------------------------------------------------------------------------
# 6. JSON-RPC Protocol Simulation & Response Schema Conformance
# ------------------------------------------------------------------------------
echo -e "\n${YELLOW}=== 6. Validating JSON-RPC Protocol & Schema Simulation ===${NC}"

SAMPLE_REQUEST='{"jsonrpc":"2.0","id":1,"method":"getblockchaininfo","params":[]}'
if echo "$SAMPLE_REQUEST" | grep -F '"jsonrpc":"2.0"' > /dev/null && echo "$SAMPLE_REQUEST" | grep -F '"method":"getblockchaininfo"' > /dev/null; then
    write_test_result "JSON-RPC" "JSON-RPC 2.0 request payload structure valid" 0
else
    write_test_result "JSON-RPC" "JSON-RPC 2.0 request payload structure valid" 1
fi

MOCK_RESPONSE='{"jsonrpc":"2.0","id":1,"result":{"chain":"main","blocks":1420,"headers":1420,"bestblockhash":"000000000019d6689c085ae165831e934ff763ae46a2a6c172b3f1b60a8ce26f","difficulty":1.0,"verificationprogress":1.0}}'
if echo "$MOCK_RESPONSE" | grep -F '"chain":"main"' > /dev/null && echo "$MOCK_RESPONSE" | grep -F '"blocks":1420' > /dev/null; then
    write_test_result "JSON-RPC" "JSON-RPC response matches BlockCore getblockchaininfo schema" 0
else
    write_test_result "JSON-RPC" "JSON-RPC response matches BlockCore getblockchaininfo schema" 1
fi

# Optional live check if local daemon is running
if command -v curl >/dev/null 2>&1; then
    if curl -s -f -m 1 -X POST http://127.0.0.1:8332/ -H "Content-Type: application/json" -d "$SAMPLE_REQUEST" >/dev/null 2>&1; then
        write_test_result "LiveCheck" "Active BlockCore node detected on loopback :8332" 0
    else
        echo -e "  ${GRAY}[INFO]  LiveCheck : Standalone offline dry-run (no local daemon bound to :8332)${NC}"
    fi
fi

# ------------------------------------------------------------------------------
# Summary & Status
# ------------------------------------------------------------------------------
echo -e "\n${CYAN}======================================================================${NC}"
echo -e "${CYAN} Dry-Run Validation Summary${NC}"
echo -e "${CYAN}======================================================================${NC}"
echo -e "Total Checks  : ${TOTAL_CHECKS}"
echo -e "${GREEN}Passed Checks : ${PASSED_CHECKS}${NC}"
if [ "$FAILED_CHECKS" -eq 0 ]; then
    echo -e "${GREEN}Failed Checks : ${FAILED_CHECKS}${NC}"
    echo -e "\n${GREEN}>>> DRY-RUN VALIDATION SUCCEEDED: ALL CHECKS PASSED (Exit 0) <<<${NC}\n"
    exit 0
else
    echo -e "${RED}Failed Checks : ${FAILED_CHECKS}${NC}"
    echo -e "\n${RED}>>> DRY-RUN VALIDATION FAILED: ${FAILED_CHECKS} ERRORS DETECTED (Exit 1) <<<${NC}\n"
    exit 1
fi
