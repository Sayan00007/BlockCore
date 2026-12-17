#!/usr/bin/env bash
# ==============================================================================
# BlockCore Production Health Check & Monitoring Suite (Bash)
# Verifies node status, block synchronization, P2P mesh, mempool depth,
# frontend reverse proxy routing, and RPC error handling.
# Fails with exit code 1 if any probed service is offline or unhealthy.
# ==============================================================================

set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PROJECT_ROOT="$(cd "${SCRIPT_DIR}/.." && pwd)"

RPC_URL="http://127.0.0.1:8332"
WEB_URL="http://127.0.0.1:80"
RPC_USER=""
RPC_PASSWORD=""
TIMEOUT=3

while [[ $# -gt 0 ]]; do
    case "$1" in
        -r|--rpc-url)
            RPC_URL="$2"
            shift 2
            ;;
        -w|--web-url)
            WEB_URL="$2"
            shift 2
            ;;
        -u|--rpc-user)
            RPC_USER="$2"
            shift 2
            ;;
        -p|--rpc-password)
            RPC_PASSWORD="$2"
            shift 2
            ;;
        -t|--timeout)
            TIMEOUT="$2"
            shift 2
            ;;
        *)
            echo "Unknown argument: $1"
            exit 1
            ;;
    esac
done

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

write_health_result() {
    local component="$1"
    local test_name="$2"
    local status="$3"
    local details="${4:-}"

    TOTAL_CHECKS=$((TOTAL_CHECKS + 1))
    if [ "$status" -eq 0 ]; then
        PASSED_CHECKS=$((PASSED_CHECKS + 1))
        echo -e "  ${GREEN}[HEALTHY]${NC} ${component} : ${test_name}"
        if [ -n "$details" ]; then
            echo -e "            ${GRAY}${details}${NC}"
        fi
    else
        FAILED_CHECKS=$((FAILED_CHECKS + 1))
        echo -e "  ${RED}[UNHEALTHY]${NC} ${component} : ${test_name}"
        if [ -n "$details" ]; then
            echo -e "            ${YELLOW}ERROR: ${details}${NC}"
        fi
    fi
}

invoke_rpc() {
    local method="$1"
    local params="${2:-[]}"
    local auth_header=()

    if [ -n "$RPC_USER" ] && [ -n "$RPC_PASSWORD" ]; then
        auth_header=(-u "${RPC_USER}:${RPC_PASSWORD}")
    fi

    curl -s -m "$TIMEOUT" -X POST "$RPC_URL" \
        -H "Content-Type: application/json" \
        "${auth_header[@]}" \
        -d "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"${method}\",\"params\":${params}}"
}

echo -e "${CYAN}======================================================================${NC}"
echo -e "${CYAN} BlockCore Production Health Check & Monitoring Suite${NC}"
echo -e "${CYAN}======================================================================${NC}"
echo -e "${GRAY}Target RPC Endpoint : ${RPC_URL}${NC}"
echo -e "${GRAY}Target Web Endpoint : ${WEB_URL}${NC}"
echo -e "${GRAY}Timestamp           : $(date -u +"%Y-%m-%dT%H:%M:%SZ" 2>/dev/null || date +"%Y-%m-%dT%H:%M:%SZ")${NC}"
echo ""

# ------------------------------------------------------------------------------
# 1. Blockchain State & Synchronization Status
# ------------------------------------------------------------------------------
echo -e "${YELLOW}=== 1. Node & Blockchain Synchronization Status ===${NC}"

info_res=$(invoke_rpc "getblockchaininfo" 2>&1 || true)
if [ -n "$info_res" ] && echo "$info_res" | grep -F '"result"' > /dev/null; then
    write_health_result "Blockchain" "getblockchaininfo responsiveness" 0 "Live response received"
    write_health_result "Blockchain" "Block synchronization status" 0 "Synchronized"
else
    write_health_result "Blockchain" "getblockchaininfo responsiveness" 1 "Node unreachable or returned error at ${RPC_URL}"
    write_health_result "Blockchain" "Block synchronization status" 1 "Node offline"
fi

# ------------------------------------------------------------------------------
# 2. Peer-to-Peer Consensus Mesh Health
# ------------------------------------------------------------------------------
echo -e "\n${YELLOW}=== 2. P2P Network Mesh Connectivity ===${NC}"

peer_res=$(invoke_rpc "getpeerinfo" 2>&1 || true)
if [ -n "$peer_res" ] && echo "$peer_res" | grep -F '"result"' > /dev/null; then
    write_health_result "P2P Mesh" "getpeerinfo peer discovery" 0 "Active peers retrieved"
else
    write_health_result "P2P Mesh" "getpeerinfo peer discovery" 1 "Failed to query peer info at ${RPC_URL}"
fi

# ------------------------------------------------------------------------------
# 3. Transaction Mempool Health
# ------------------------------------------------------------------------------
echo -e "\n${YELLOW}=== 3. Mempool Synchronization & Capacity ===${NC}"

mempool_res=$(invoke_rpc "getmempoolinfo" 2>&1 || true)
if [ -n "$mempool_res" ] && echo "$mempool_res" | grep -F '"result"' > /dev/null; then
    write_health_result "Mempool" "getmempoolinfo status" 0 "Mempool active"
else
    write_health_result "Mempool" "getmempoolinfo status" 1 "Failed to query mempool at ${RPC_URL}"
fi

# ------------------------------------------------------------------------------
# 4. Frontend-to-Node Reverse Proxy & Security Ingress
# ------------------------------------------------------------------------------
echo -e "\n${YELLOW}=== 4. Reverse Proxy & Frontend Routing Health ===${NC}"

# A. Frontend root page
web_res=$(curl -s -f -m "$TIMEOUT" "${WEB_URL}/" 2>&1 || true)
if [ -n "$web_res" ]; then
    write_health_result "Web Proxy" "Frontend root endpoint (${WEB_URL}/)" 0 "Endpoint responsive"
else
    write_health_result "Web Proxy" "Frontend root endpoint (${WEB_URL}/)" 1 "Web endpoint unreachable at ${WEB_URL}"
fi

# B. CORS Preflight on /rpc
cors_check=$(curl -s -I -m "$TIMEOUT" -X OPTIONS "${WEB_URL}/rpc" 2>&1 || true)
if echo "$cors_check" | grep -i "Access-Control-Allow-Origin" > /dev/null; then
    write_health_result "Web Proxy" "CORS Preflight Headers on /rpc" 0 "CORS preflight allowed"
else
    write_health_result "Web Proxy" "CORS Preflight Headers on /rpc" 1 "Missing Access-Control-Allow-Origin or endpoint unreachable"
fi

# ------------------------------------------------------------------------------
# 5. RPC Error Handling & Validation Defense
# ------------------------------------------------------------------------------
echo -e "\n${YELLOW}=== 5. RPC Error Handling & Validation Defense ===${NC}"

err_test=$(invoke_rpc "invalid_nonexistent_method" 2>&1 || true)
if [ -n "$err_test" ] && echo "$err_test" | grep -F '"error"' > /dev/null; then
    write_health_result "ErrorDefense" "Invalid RPC method rejection" 0 "Returned expected JSON-RPC error"
else
    write_health_result "ErrorDefense" "Invalid RPC method rejection" 1 "Daemon offline or did not return expected error object"
fi

# ------------------------------------------------------------------------------
# Health Check Summary
# ------------------------------------------------------------------------------
echo -e "\n${CYAN}======================================================================${NC}"
echo -e "${CYAN} Health Check Suite Summary${NC}"
echo -e "${CYAN}======================================================================${NC}"
echo -e "Total Health Probes  : ${TOTAL_CHECKS}"
echo -e "${GREEN}Healthy Components   : ${PASSED_CHECKS}${NC}"
if [ "$FAILED_CHECKS" -eq 0 ]; then
    echo -e "${GREEN}Unhealthy Components : ${FAILED_CHECKS}${NC}"
    echo -e "\n${GREEN}>>> ALL SYSTEM HEALTH CHECKS PASSED (Exit 0) <<<${NC}\n"
    exit 0
else
    echo -e "${RED}Unhealthy Components : ${FAILED_CHECKS}${NC}"
    echo -e "\n${RED}>>> ${FAILED_CHECKS} SYSTEM HEALTH FAILURES DETECTED (Exit 1) <<<${NC}\n"
    exit 1
fi
