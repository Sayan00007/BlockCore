# BlockCore Production Deployment Guide

A comprehensive, step-by-step operational runbook for deploying the **BlockCore C++ blockchain node daemon** (`blockcore_node`) and the **Web Wallet UI** (`wallet-ui`) on the public internet for **$0/month** using enterprise-grade free cloud infrastructure.

---

## Table of Contents
1. [Free Hosting Strategy & Evaluation Summary](#1-free-hosting-strategy--evaluation-summary)
2. [Architecture Overview & Network Topology](#2-architecture-overview--network-topology)
3. [Prerequisites & Account Setup](#3-prerequisites--account-setup)
4. [Compute Instance Provisioning (OCI Ampere A1)](#4-compute-instance-provisioning-oci-ampere-a1)
5. [Host Environment & Docker Installation](#5-host-environment--docker-installation)
6. [Network & Firewall Security Configuration](#6-network--firewall-security-configuration)
7. [Cloudflare Tunnel & Ingress Setup (Zero Open RPC Ports)](#7-cloudflare-tunnel--ingress-setup-zero-open-rpc-ports)
8. [Web Wallet Deployment Options](#8-web-wallet-deployment-options)
   - [Option A: Cloudflare Pages Edge Deployment (Recommended)](#option-a-cloudflare-pages-edge-deployment-recommended)
   - [Option B: Unified Production Docker Compose Deployment](#option-b-unified-production-docker-compose-deployment)
9. [Security Hardening Runbook](#9-security-hardening-runbook)
10. [Live Deployment Step-by-Step Runbook](#10-live-deployment-step-by-step-runbook)
11. [Troubleshooting & Verification](#11-troubleshooting--verification)

---

## 1. Free Hosting Strategy & Evaluation Summary

Deploying a stateful Layer-1 blockchain node daemon together with an interactive web wallet presents distinct infrastructure demands:
1. **The Node Daemon (`blockcore_node`)**: A compiled C++23 binary running continuous Proof-of-Work verification, peer-to-peer (P2P) TCP socket gossip, and high-frequency LevelDB disk writes for blocks and UTXO state.
2. **The Web Wallet (`wallet-ui`)**: A Next.js 16 / React 19 application exporting static HTML/JS/CSS assets that query the blockchain via JSON-RPC.

### Infrastructure Provider Comparison Matrix

| Evaluation Dimension | Oracle Cloud (OCI) Always Free (Ampere A1) | Google Cloud (GCP) Free Tier (e2-micro) | AWS Free Tier (EC2 t2/t3.micro) | Free PaaS (Render, Fly, Koyeb) |
| :--- | :--- | :--- | :--- | :--- |
| **Compute Allowance** | **4 OCPUs (Arm64 Neoverse N1)** | 0.25 vCPU baseline (burstable) | 1 vCPU (burst credit model) | Shared 0.1 vCPU (sleeps on idle) |
| **RAM Allocation** | **24 GB RAM** | 1.0 GB RAM | 1.0 GB RAM | 256 MB – 512 MB |
| **Disk Storage** | **200 GB Block Volume** | 30 GB Standard HDD | 30 GB EBS General Purpose | Ephemeral (wiped on restart) |
| **Outbound Egress** | **10 TB / month free** | 1 GB / month free ($0.12/GB over) | 100 GB / month ($0.09/GB over) | 100 GB / month |
| **Raw TCP P2P Ports**| **Full Support (Any TCP/UDP)** | Full Support | Full Support | **HTTP/HTTPS only (P2P blocked)** |
| **IPv4 Address** | **1 Free Reserved Public IPv4** | 1 Ephemeral / Static IPv4 | **Billed ($0.005/hr after trial)** | Shared proxy Anycast |
| **C++23 Compilation**| **Native 4-core parallel build** | Fails with Linux OOM Crash | Fails with Linux OOM Crash | Incapable (Resource limits) |
| **Suitability Verdict**| **RECOMMENDED (Rank #1)** | **DISQUALIFIED (Egress billing trap)**| **DISQUALIFIED (12-mo limit + fees)**| **DISQUALIFIED (No TCP/ephemeral)**|

### Conclusion
- **Backend Node**: **Oracle Cloud Infrastructure (OCI) Always Free Tier (Ampere A1)** is the only free cloud compute provider that delivers the 24 GB RAM, 4 dedicated physical cores, 200 GB block storage, and 10 TB monthly egress required to run a real blockchain consensus daemon 24/7.
- **Frontend Wallet**: **Cloudflare Pages** delivers unmetered bandwidth, automated SSL/TLS termination, and edge caching across 300+ Anycast points of presence worldwide.

---

## 2. Architecture Overview & Network Topology

```
+---------------------------------------------------------------------------------------------------+
|                                       PUBLIC INTERNET                                             |
|                                                                                                   |
|    +-----------------------------+                             +-----------------------------+    |
|    |      Browser Web Wallet     |                             |      Remote P2P Peer        |    |
|    | https://wallet.yourdomain   |                             |   (External Node Daemon)    |    |
|    +--------------+--------------+                             +--------------+--------------+    |
+-------------------|-----------------------------------------------------------|-------------------+
                    | HTTPS / JSON-RPC                                          | Raw TCP Wire
                    | (Port 443)                                                | Protocol (Port 9333)
                    v                                                           |
+-------------------------------------------------------+                       |
| CLOUDFLARE EDGE (Anycast CDN, DDoS, WAF)              |                       |
|                                                       |                       |
|   - Cloudflare Pages: Serves static wallet-ui         |                       |
|   - Edge TLS Termination: Managed Universal SSL       |                       |
|   - Cloudflare Tunnel: Outbound QUIC/HTTP2 tunnel     |                       |
+---------------------------+---------------------------+                       |
                            | Encrypted Outbound Tunnel                         |
                            | (Zero open inbound RPC ports!)                    |
                            v                                                   |
+-------------------------------------------------------------------------------|-------------------+
| OCI ALWAYS FREE INSTANCE (Ubuntu 24.04 LTS on Ampere A1 ARM64)                |                   |
|                                                                               |                   |
|   +---------------------------------------------------------------------------v---------------+   |
|   | Host Firewall (OCI VCN Security List & UFW):                                              |   |
|   |   - Port 9333/tcp: ALLOW from 0.0.0.0/0 (P2P Wire Protocol)                               |   |
|   |   - Port 22/tcp:   ALLOW from Administrator IP only (SSH key only)                        |   |
|   |   - Port 8332/tcp: DENY ALL from WAN (Loopback / Container Network only)                  |   |
|   +-------------------------------------------------------------------------------------------+   |
|                                                                                                   |
|   +--------------------------------------- Docker Compose ------------------------------------+   |
|   |                                                                                           |   |
|   |  +--------------------+      +--------------------+      +-----------------------------+  |   |
|   |  | cloudflared        |      | nginx              |      | blockcore_node              |  |   |
|   |  | (Tunnel Ingress)   |----->| (Reverse Proxy)    |----->| (C++23 Consensus Daemon)    |  |   |
|   |  | Ingress: /rpc      |      | Rate Limit: 10r/s  |      | P2P: 0.0.0.0:9333 (Exposed) |  |   |
|   |  +--------------------+      | CORS: Whitelist    |      | RPC: 127.0.0.1:8332 (Local) |  |   |
|   |                              +--------------------+      | Storage: /data/blockcore    |  |   |
|   |                                                          +-----------------------------+  |   |
|   +-------------------------------------------------------------------------------------------+   |
+---------------------------------------------------------------------------------------------------+
```
*Note: Under Docker Compose, `nginx` and `cloudflared` attach directly to `blockcore_node`'s network namespace (`network_mode: "service:blockcore_node"`). This allows Nginx to communicate with `blockcore_node`'s JSON-RPC server directly over loopback (`127.0.0.1:8332`) with zero packet rejection, while keeping port 8332 completely unexposed to the host and external network.*

### The Mixed-Content Problem & Resolution
When web browsers load `wallet-ui` over HTTPS, calling plain `http://<ip>:8332` causes browsers to block the request immediately under the **W3C Mixed Content specification**.
By routing RPC requests through **Cloudflare Tunnel (`cloudflared`)** or an **Nginx HTTPS reverse proxy**, all frontend-to-node communication stays on encrypted HTTPS (`https://rpc.yourdomain.com`), while the C++ daemon's internal RPC port remains strictly bound to `127.0.0.1` and closed to WAN scanners.

---

## 3. Prerequisites & Account Setup

### Step 3.1: Oracle Cloud Infrastructure (OCI) Account
1. Visit [oracle.com/cloud/free](https://www.oracle.com/cloud/free/) and sign up for an **Always Free** account.
2. Complete identity verification with a credit/debit card (a temporary $1 authorization holds and reverses).
3. **Crucial Pro-Tip (Pay-As-You-Go Upgrade)**:
   - In the OCI Console, navigate to **Billing & Cost Management** → **Upgrade and Manage Payment**.
   - Upgrade to **Pay As You Go (PAYG)**.
   - *Why*: Oracle never charges PAYG accounts for resources within the Always Free limits. Upgrading lifts the "Out of host capacity" queue locks on Ampere A1 instances and exempts your tenancy from Oracle's idle instance reclamation policy.

### Step 3.2: Cloudflare Account & Domain Setup
1. Create a free account at [cloudflare.com](https://dash.cloudflare.com/sign-up).
2. Add your custom domain (or obtain a free domain via DuckDNS/Freenom/Cloudflare Registrar).
3. Update your domain registrar's nameservers to point to Cloudflare's assigned nameservers.
4. Verify active status on the Cloudflare dashboard.

---

## 4. Compute Instance Provisioning (OCI Ampere A1)

### Step 4.1: Create Compute Instance
1. In the OCI Console, open the burger menu: **Compute** → **Instances** → click **Create Instance**.
2. **Name**: `blockcore-production-node-01`
3. **Placement & Availability Domain**: Select `AD-1` (or whichever AD reports capacity).
4. **Image and Shape**:
   - Click **Edit Image and Shape**.
   - **Image**: Select **Canonical Ubuntu 24.04 LTS** (or Ubuntu 22.04 LTS).
   - **Shape**: Select **Ampere (ARM)** → **VM.Standard.A1.Flex**.
   - **OCPUs**: Slide to `4` (or `2` if sharing across 2 VMs).
   - **Memory**: Slide to `24 GB` (or `12 GB`).
5. **Networking (VCN)**:
   - Select **Create new Virtual Cloud Network**.
   - Ensure **Assign a public IPv4 address** is checked (**Yes**).
6. **Add SSH Keys**:
   - Select **Generate a key pair for me** and download both the private and public keys, or paste your existing public SSH key (`~/.ssh/id_ed25519.pub`).
7. **Boot Volume**:
   - Check **Use in-transit encryption**.
   - Set Boot Volume size to `100 GB` (within the 200 GB Always Free limit).
8. Click **Create** and wait 60–90 seconds for the instance status to transition to **Running**.
9. Record the assigned **Public IPv4 Address** (e.g. `140.238.xxx.xxx`).

---

## 5. Host Environment & Docker Installation

### Step 5.1: SSH into OCI Instance
```bash
# Set appropriate permissions on your private SSH key
chmod 400 blockcore-key.key

# Connect as ubuntu user
ssh -i blockcore-key.key ubuntu@<YOUR_OCI_PUBLIC_IP>
```

### Step 5.2: System Update & Docker Installation
Execute the following on the OCI instance:

```bash
# 1. Update package index and upgrade existing packages
sudo apt-get update && sudo apt-get upgrade -y

# 2. Install essential system utilities
sudo apt-get install -y \
    ca-certificates \
    curl \
    gnupg \
    lsb-release \
    git \
    ufw \
    fail2ban \
    htop \
    jq

# 3. Add Docker official GPG key and APT repository
sudo install -m 0755 -d /etc/apt/keyrings
curl -fsSL https://download.docker.com/linux/ubuntu/gpg | sudo gpg --dearmor -o /etc/apt/keyrings/docker.gpg
sudo chmod a+r /etc/apt/keyrings/docker.gpg

echo \
  "deb [arch=$(dpkg --print-architecture) signed-by=/etc/apt/keyrings/docker.gpg] https://download.docker.com/linux/ubuntu \
  $(. /etc/os-release && echo "$VERSION_CODENAME") stable" | \
  sudo tee /etc/apt/sources.list.d/docker.list > /dev/null

# 4. Install Docker Engine, CLI, and Docker Compose Plugin
sudo apt-get update
sudo apt-get install -y docker-ce docker-ce-cli containerd.io docker-buildx-plugin docker-compose-plugin

# 5. Add ubuntu user to docker group (avoid sudo for docker commands)
sudo usermod -aG docker $USER
newgrp docker

# 6. Verify Docker installation
docker --version
docker compose version
```

---

## 6. Network & Firewall Security Configuration

### Step 6.1: OCI Virtual Cloud Network (VCN) Ingress Rules
OCI instances sit behind an external cloud firewall (Security List). You must open P2P port 9333 while keeping RPC port 8332 blocked.

1. In the OCI Console, go to **Networking** → **Virtual Cloud Networks**.
2. Click your VCN → click **Security Lists** → click **Default Security List for <VCN>**.
3. Under **Ingress Rules**, click **Add Ingress Rules**:
   - **Rule 1: P2P Wire Protocol**
     - Source CIDR: `0.0.0.0/0`
     - IP Protocol: `TCP`
     - Destination Port Range: `9333`
     - Description: `BlockCore P2P Consensus Wire Protocol`
   - **Rule 2: Web HTTP Ingress (If using unified Nginx without Tunnel)**
     - Source CIDR: `0.0.0.0/0`
     - IP Protocol: `TCP`
     - Destination Port Range: `80,443`
     - Description: `HTTP/HTTPS Reverse Proxy`
4. **CRITICAL VERIFICATION**: Verify that destination port `8332` is **NOT** listed in Ingress Rules!

### Step 6.2: Host OS Firewall (UFW & iptables)
Oracle Cloud images have strict default iptables rules. Configure UFW properly:

```bash
# Allow SSH (Port 22)
sudo ufw allow 22/tcp comment 'SSH Administration'

# Allow BlockCore P2P Wire Protocol (Port 9333)
sudo ufw allow 9333/tcp comment 'BlockCore P2P Wire Protocol'

# Allow Web traffic if using local Nginx
sudo ufw allow 80/tcp comment 'HTTP Web'
sudo ufw allow 443/tcp comment 'HTTPS Web'

# Deny JSON-RPC from external WAN
sudo ufw deny 8332/tcp comment 'BlockCore RPC Internal Loopback Only'

# Enable UFW
sudo ufw --force enable
sudo ufw status verbose
```

---

## 7. Cloudflare Tunnel & Ingress Setup (Zero Open RPC Ports)

Cloudflare Tunnel creates a secure, encrypted, outbound-only connection from your OCI instance to Cloudflare’s global edge. This eliminates the need to open port 80/443 on the VPS or manage Let's Encrypt certificates manually.

### Step 7.1: Authenticate Cloudflare Tunnel
On the OCI instance:

```bash
# 1. Download and install cloudflared binary
curl -fsSL https://github.com/cloudflare/cloudflared/releases/latest/download/cloudflared-linux-arm64.deb -o cloudflared.deb
sudo dpkg -i cloudflared.deb
rm cloudflared.deb

# 2. Authenticate cloudflared with your Cloudflare account
cloudflared tunnel login
# Copy the printed authorization URL into your browser, select your domain, and confirm authorization.
# A cert.pem certificate will be generated at ~/.cloudflared/cert.pem
```

### Step 7.2: Create the Named Tunnel
```bash
# Create tunnel named 'blockcore-prod'
cloudflared tunnel create blockcore-prod

# Output will display:
# Created tunnel blockcore-prod with id: 12345678-abcd-1234-abcd-123456789abc
# Record this Tunnel UUID!
export TUNNEL_ID="<YOUR_TUNNEL_UUID>"
```

### Step 7.3: Route DNS Records to Tunnel
```bash
# Route rpc subdomain (e.g. rpc.yourdomain.com) to the tunnel
cloudflared tunnel route dns blockcore-prod rpc.yourdomain.com

# Route wallet subdomain (if using unified compose)
cloudflared tunnel route dns blockcore-prod wallet.yourdomain.com
```

### Step 7.4: Generate Cloudflare Tunnel Configuration
When running Cloudflare Tunnel inside Docker Compose, substitute your environment variables to create the concrete `config.yml` from `deploy/cloudflared.yml.template`:
```bash
mkdir -p deploy/cloudflared
cp ~/.cloudflared/${TUNNEL_ID}.json deploy/cloudflared/${TUNNEL_ID}.json
export TUNNEL_ID="<YOUR_TUNNEL_UUID>"
export DOMAIN="<YOUR_DOMAIN>"
envsubst < deploy/cloudflared.yml.template > deploy/cloudflared/config.yml
```

---

## 8. Web Wallet Deployment Options

You have two production-ready options for hosting the frontend web wallet:

### Option A: Cloudflare Pages Edge Deployment (Recommended)
This approach serves `wallet-ui` entirely from Cloudflare's global edge network ($0/month, unlimited bandwidth, zero server load on OCI VM).

1. Build static export locally or in CI:
   ```bash
   cd wallet-ui
   # Point RPC URL to your Cloudflare Tunnel HTTPS endpoint
   export NEXT_PUBLIC_RPC_URL="https://rpc.yourdomain.com"
   npm install
   npm run build
   # Outputs static files to wallet-ui/out/
   ```
2. Deploy to Cloudflare Pages via Wrangler CLI:
   ```bash
   npx wrangler pages deploy out --project-name=blockcore-wallet
   ```
3. In Cloudflare Dashboard:
   - Navigate to **Workers & Pages** → `blockcore-wallet`.
   - Go to **Custom Domains** → attach `wallet.yourdomain.com`.

### Option B: Unified Production Docker Compose Deployment
Run the web wallet and reverse proxy directly on the OCI VM alongside `blockcore_node`.
The included `deploy/docker-compose.prod.yml` orchestrates:
- `blockcore_node`: Listening on P2P 9333 (WAN) and RPC 8332 (strictly local loopback). Mounts host persistent storage `${BLOCKCORE_DATA_DIR:-./data/blockcore}:/data/blockcore` ensuring `blockcore.conf` is loaded and blockchain state persists.
- `nginx`: Shares the network namespace with `blockcore_node` (`network_mode: "service:blockcore_node"`). Serves static wallet files at `/`, restores real client IPs (`CF-Connecting-IP` / `X-Forwarded-For`), enforces 10r/s per-client rate limiting, and proxies `/rpc` and `/rpc/` directly to `127.0.0.1:8332` over zero-overhead loopback without cross-container network routing issues.
- `cloudflared`: Connects outbound to Cloudflare Anycast Edge (`network_mode: "service:blockcore_node"`), securely routing ingress traffic to Nginx on `127.0.0.1:80` with zero open inbound host ports.

---

## 9. Security Hardening Runbook

### 9.1 Fail2ban Configuration
Protect SSH and HTTP against brute-force attacks:

```bash
# Create local fail2ban configuration
sudo cp /etc/fail2ban/jail.conf /etc/fail2ban/jail.local

# Configure SSH jail
sudo tee /etc/fail2ban/jail.d/blockcore-ssh.local << 'EOF'
[sshd]
enabled = true
port = 22
filter = sshd
logpath = /var/log/auth.log
maxretry = 3
findtime = 600
bantime = 86400
EOF

sudo systemctl restart fail2ban
sudo fail2ban-client status sshd
```

### 9.2 Rate Limiting & Payload Defense
As implemented in `deploy/nginx.conf`:
- Rate limiting is enforced at **10 requests/sec with burst 20** per client IP.
- Payloads are restricted to **2MB max body size** to block memory exhaustion attacks.
- Only HTTP `POST` and `OPTIONS` verbs are allowed for `/rpc`.

### 9.3 RPC Authentication
In `deploy/blockcore.conf`:
Set strong random credentials:
```ini
rpcuser=blockcore_admin
rpcpassword=A_VERY_LONG_SECURE_RANDOM_TOKEN_HERE_64_CHARS
```

---

## 10. Live Deployment Step-by-Step Runbook

Follow these exact commands on your OCI Ubuntu 24.04 server:

```bash
# 1. Clone repository
git clone https://github.com/your-org/BlockCore.git /home/ubuntu/BlockCore
cd /home/ubuntu/BlockCore

# 2. Prepare deployment directories and configuration
mkdir -p deploy/data/blockcore
cp deploy/.env.example deploy/.env
cp deploy/blockcore.conf.template deploy/data/blockcore/blockcore.conf

# 3. Generate secure RPC credentials
RPC_PW=$(openssl rand -hex 32)
sed -i "s/CHANGE_ME_TO_A_SECURE_RANDOM_PASSWORD_64_CHARS/$RPC_PW/g" deploy/.env
sed -i "s/GENERATE_SECURE_RANDOM_PASSWORD_HERE/$RPC_PW/g" deploy/data/blockcore/blockcore.conf

# 4. Configure domain and tunnel ID in deploy/.env
# Replace 'yourdomain.com' and '<TUNNEL_ID>' with your values
nano deploy/.env

# 5. Prepare Cloudflare Tunnel credentials and generate config.yml for Docker Compose
mkdir -p deploy/cloudflared
cp ~/.cloudflared/${TUNNEL_ID}.json deploy/cloudflared/${TUNNEL_ID}.json
export TUNNEL_ID DOMAIN
envsubst < deploy/cloudflared.yml.template > deploy/cloudflared/config.yml

# 6. Execute dry-run configuration validation script
./scripts/dry_run_validation.sh

# 7. Build and start production stack
docker compose -f deploy/docker-compose.prod.yml up -d --build

# 8. Check running containers status
docker compose -f deploy/docker-compose.prod.yml ps

# 9. Verify node logs and healthcheck
docker compose -f deploy/docker-compose.prod.yml logs -f blockcore_node
```

---

## 11. Troubleshooting & Verification

### 11.1 Verify P2P Wire Protocol Connectivity
Test that P2P port 9333 is accepting inbound TCP connections from remote peers:
```bash
# Check socket binding on host
ss -tulpn | grep 9333
# Expected output:
# tcp LISTEN 0 128 0.0.0.0:9333 0.0.0.0:*

# Test from an external machine:
nc -zv <OCI_PUBLIC_IP> 9333
# Expected: Connection to <OCI_PUBLIC_IP> 9333 port [tcp/*] succeeded!
```

### 11.2 Verify Loopback RPC Isolation
Ensure port 8332 is NOT accessible from the internet:
```bash
# Test from an external machine:
nc -zv -w 3 <OCI_PUBLIC_IP> 8332
# Expected: Connection timed out / filtered (Must NOT succeed)
```

### 11.3 Test JSON-RPC via Nginx Proxy
```bash
# Test internal JSON-RPC via Nginx reverse proxy
curl -s -X POST http://127.0.0.1:80/rpc \
  -H "Content-Type: application/json" \
  -d '{"jsonrpc":"2.0","id":1,"method":"getblockchaininfo","params":[]}' | jq .
```

### 11.4 Run Automated Health Check Suite
```bash
# Execute comprehensive health check script
./scripts/health_check.sh
```

---
*BlockCore Infrastructure Deployment Guide — Maintained by the BlockCore Core Team.*
