# BlockCore Production-Ready Free Deployment Guide & Scaling Architecture

This guide provides an end-to-end, zero-cost ($0/month permanent) deployment strategy for taking the **BlockCore** blockchain network and **Web Wallet UI** live on the public internet, along with a production scaling roadmap for future expansion.

---

## 1. Evaluated Free-Tier Architecture ($0/month)

Deploying a stateful blockchain node alongside an interactive web wallet presents two fundamentally different infrastructure needs:
- **C++ Blockchain Node Daemon (`blockcore_node`)**: A compiled C++23 binary performing continuous Proof-of-Work consensus, LevelDB UTXO and block storage, and raw bidirectional TCP P2P wire communication on port `9333`.
- **Web Wallet (`wallet-ui`)**: A Next.js 16 + React 19 web application communicating with the node via JSON-RPC.

| Component | Selected Free Tier Provider | Specification & Rationale |
| :--- | :--- | :--- |
| **Blockchain Node Daemon** | **Oracle Cloud Infrastructure (OCI) Always Free (Ampere A1)** | **4 OCPU (Arm64), 24 GB RAM, 200 GB persistent block storage, 10 TB/month free egress, static public IPv4.** Provides the CPU, RAM, and persistent disk IOPS required for C++23 builds, LevelDB caching, and continuous 24/7 P2P sync. |
| **Web Wallet UI** | **Cloudflare Pages** | **Unmetered bandwidth, 300+ Anycast edge PoPs, automated SSL/TLS certificates.** Deploys the static HTML/JS export from `wallet-ui/out/` directly to Cloudflare's global edge network with zero cold starts. |
| **Secure RPC Ingress** | **Cloudflare Zero Trust Tunnel (`cloudflared`)** | Creates an outbound-only encrypted tunnel from your OCI VM to Cloudflare (`https://rpc.yourdomain.com`). Eliminates browser HTTPS-to-HTTP mixed content blocks and terminates SSL **with zero open RPC ports to the public WAN**. |

---

## 2. Ingress & Network Security Topology

```
+-----------------------------------------------------------------------------------------+
|                                    PUBLIC INTERNET                                      |
+-----------------------------------------------------------------------------------------+
       |                                              |
       | P2P Wire Protocol (TCP 9333)                 | HTTPS Queries (Port 443)
       v                                              v
+-------------------------------+             +-------------------------------------------+
|   OCI Compute Host Firewall   |             |           Cloudflare Global Edge          |
|    (UFW & Security Lists)     |             |  - Anycast CDN (wallet.yourdomain.com)    |
| - Port 9333/tcp: Open WAN     |             |  - Zero Trust Tunnel (rpc.yourdomain.com) |
| - Port 8332/tcp: CLOSED WAN   |             +-------------------------------------------+
| - Port 22/tcp: SSH Key Only   |                                   |
+-------------------------------+                                   | Outbound Encrypted
       |                                                            | Tunnel (No open ports)
       |                                                            v
+-----------------------------------------------------------------------------------------+
|                        DOCKER COMPOSE RUNTIME (OCI Ampere A1)                           |
|                                                                                         |
|  +-----------------------------------------------------------------------------------+  |
|  |                 SHARED CONTAINER NETWORK NAMESPACE: blockcore_node                |  |
|  |                                                                                   |  |
|  |   [blockcore_node]                                                                |  |
|  |   - P2P Daemon: 0.0.0.0:9333 (Consensus gossip with network peers)                |  |
|  |   - JSON-RPC Server: 127.0.0.1:8332 (Strict loopback isolation)                   |  |
|  |             ^                                                                     |  |
|  |             | Zero-hop loopback connection (127.0.0.1)                            |  |
|  |             v                                                                     |  |
|  |   [nginx reverse proxy]                                                           |  |
|  |   - Real-IP restoration (CF-Connecting-IP / X-Forwarded-For)                      |  |
|  |   - Rate limiting: 10 req/s, burst 20 per client IP                               |  |
|  |   - Request body ceiling: 2 MB maximum payload                                    |  |
|  |   - CORS preflight OPTIONS handling (Access-Control-Allow-Origin: *)              |  |
|  |   - Routes /rpc and /rpc/ directly to upstream loopback 127.0.0.1:8332            |  |
|  |             ^                                                                     |  |
|  |             | Localhost HTTP Forwarding                                            |  |
|  |   [cloudflared tunnel agent] <----------------------------------------------------+  |
|  |   - Establishes outbound TLS tunnel to Cloudflare Edge                               |
|  +-----------------------------------------------------------------------------------+  |
|                                                                                         |
|  Host Volume Mount: ./data/blockcore -> /data/blockcore (LevelDB chainstate & conf)     |
+-----------------------------------------------------------------------------------------+
```

---

## 3. Directory Layout & Deployment Manifests

All configuration files and deployment manifests are available directly within the repository:

```
BlockCore/
├── deploy/
│   ├── .env.example               # Template environment configuration
│   ├── blockcore.conf.template    # Production daemon configuration template
│   ├── cloudflared.yml            # Cloudflare Tunnel ingress configuration
│   ├── cloudflared.yml.template   # Parameterized Cloudflare Tunnel template
│   ├── docker-compose.prod.yml    # Production container orchestration
│   ├── Dockerfile.node            # Multi-stage C++23 node build (Ubuntu 24.04 + non-root UID 1000)
│   ├── Dockerfile.wallet          # Next.js 16 static export + Alpine Nginx
│   └── nginx.conf                 # Hardened reverse proxy (CORS, 10r/s rate limits, 2MB body limit)
├── docs/
│   ├── DEPLOYMENT_GUIDE.md        # Comprehensive 450+ line production runbook
│   └── SCALING_ROADMAP.md         # Metric-driven scaling guide across 3 infrastructure tiers
├── scripts/
│   ├── dry_run_validation.ps1     # Automated dry-run validation (PowerShell, 52/52 assertions)
│   ├── dry_run_validation.sh      # Automated dry-run validation (Bash, 52/52 assertions)
│   ├── health_check.ps1           # Dual-state production health monitoring (PowerShell)
│   └── health_check.sh            # Dual-state production health monitoring (Bash)
└── wallet-ui/
    └── src/app/api.ts             # Dynamic RPC client (NEXT_PUBLIC_RPC_URL or /rpc fallback)
```

---

## 4. Step-by-Step Live Deployment Instructions

### Step 1: Provision the OCI Ampere A1 Instance ($0/month)
1. Sign up for an **Oracle Cloud Always Free** account at [cloud.oracle.com](https://cloud.oracle.com).
2. Go to **Compute > Instances > Create Instance**:
   - **Image**: `Ubuntu 24.04 LTS` (Canonical).
   - **Shape**: Click *Change Shape* > **Ampere** > `VM.Standard.A1.Flex`.
   - **Allocations**: Configure **4 OCPUs and 24 GB RAM**.
   - **Boot Volume**: Select *Custom Boot Volume Size* and specify **200 GB** (100% covered under Always Free).
   - **Networking**: Ensure *Assign a public IPv4 address* is checked.
   - **SSH Keys**: Upload or save your public SSH key.
3. Go to **Networking > Virtual Cloud Networks > [Your VCN] > Security Lists > Default Security List**:
   - Click **Add Ingress Rules**:
     - **Source CIDR**: `0.0.0.0/0`
     - **IP Protocol**: `TCP`
     - **Destination Port Range**: `9333`
     - **Description**: `BlockCore P2P Wire Protocol`
   - **IMPORTANT**: Keep port `8332` (JSON-RPC) **strictly absent** from ingress rules. It must not be reachable directly from the public internet.

---

### Step 2: Configure Host Firewall & Docker
SSH into your remote instance:
```bash
ssh -i /path/to/ssh-key ubuntu@<YOUR_OCI_PUBLIC_IP>

# 1. Update OS packages and install core utilities
sudo apt update && sudo apt upgrade -y
sudo apt install -y curl ufw fail2ban ca-certificates git gettext-base

# 2. Configure UFW host firewall
sudo ufw default deny incoming
sudo ufw default allow outgoing
sudo ufw allow 22/tcp     # SSH management
sudo ufw allow 9333/tcp   # P2P wire consensus protocol
sudo ufw enable

# 3. Install official Docker CE and Compose plugin
curl -fsSL https://get.docker.com | sudo sh
sudo usermod -aG docker ubuntu
newgrp docker

# Verify Docker installation
docker version && docker compose version
```

---

### Step 3: Clone Repository & Configure Environment
```bash
# 1. Clone repository
git clone https://github.com/Sayan00007/BlockCore.git
cd BlockCore

# 2. Prepare persistent data volume for non-root user (UID 1000)
mkdir -p ./data/blockcore
sudo chown -R 1000:1000 ./data/blockcore

# 3. Create production environment file
cp deploy/.env.example .env
nano .env
```
Populate `.env` with your values:
```bash
P2P_PORT=9333
RPC_PORT=8332
DOMAIN=yourdomain.com
RPC_DOMAIN=rpc.yourdomain.com
RPC_USER=admin
RPC_PASSWORD=generate_strong_secret_password_here
CLOUDFLARE_TUNNEL_TOKEN=eyJh... # Copied in Step 4
```

Generate the production node configuration:
```bash
envsubst < deploy/blockcore.conf.template > ./data/blockcore/blockcore.conf
```

---

### Step 4: Configure Cloudflare Zero Trust Tunnel
1. Log in to the [Cloudflare Zero Trust Dashboard](https://one.dash.cloudflare.com/).
2. Navigate to **Networks > Tunnels > Add a Tunnel**.
3. Choose **Cloudflared** and name the tunnel `blockcore-prod`.
4. Copy the generated **Tunnel Token** and paste it into `.env` as `CLOUDFLARE_TUNNEL_TOKEN`.
5. Under the **Public Hostnames** tab:
   - **Subdomain**: `rpc`
   - **Domain**: `yourdomain.com`
   - **Service Type**: `HTTP`
   - **URL**: `127.0.0.1:80`
   - **Additional application settings**: Leave timeouts at default.

---

### Step 5: Start Production Containers
Launch the container stack:
```bash
# Build images and start services in background
docker compose -f deploy/docker-compose.prod.yml up -d --build

# Verify container status and health checks
docker compose -f deploy/docker-compose.prod.yml ps
```

You should see:
* `blockcore_node`: Status `Up (healthy)`, port `0.0.0.0:9333->9333/tcp`.
* `blockcore_nginx`: Status `Up`, running in node network namespace.
* `blockcore_cloudflared`: Status `Up`, outbound connection to Cloudflare active.

---

### Step 6: Deploy Web Wallet to Cloudflare Pages (Free)
You can deploy the frontend directly from your local terminal or via GitHub CI/CD:

```bash
cd wallet-ui
npm install

# Build the Next.js static export pointing to your public RPC tunnel
NEXT_PUBLIC_RPC_URL=https://rpc.yourdomain.com npm run build

# Deploy to Cloudflare Pages using Wrangler
npx wrangler pages deploy out --project-name=blockcore-wallet
```

Once deployed, Cloudflare Pages will assign a URL like `https://blockcore-wallet.pages.dev` (or you can bind your custom domain `https://wallet.yourdomain.com`).

---

## 5. Verification & Health Monitoring

### Automated Dry-Run Validation (Offline & CI Compatible)
You can test the entire configuration without active cloud credentials or spending any money:

```powershell
# PowerShell (Windows)
powershell -ExecutionPolicy Bypass -File .\scripts\dry_run_validation.ps1

# Bash (Linux / macOS)
bash ./scripts/dry_run_validation.sh
```
**Result**: **52/52 Checks Passed (Exit code 0)**.
* Validates container definitions, volume paths, non-root user permissions, and port assignments.
* Verifies Nginx rate-limiting (10 req/s), CORS policies, 2MB body limit, and real-IP extraction.
* Validates RPC client routing and parameter compatibility.

### Production Live Health Checks
Monitor your live deployment from any machine:
```powershell
# Query live endpoints
powershell -ExecutionPolicy Bypass -File .\scripts\health_check.ps1 -RpcUrl https://rpc.yourdomain.com -WebUrl https://wallet.yourdomain.com
```
* **Live Mode**: Validates `getblockchaininfo`, consensus sync height, peer count, mempool depth, and SSL/CORS headers (`Exit code 0`).
* **Failure Mode**: Accurately fails with diagnostic error details if any service goes down (`Exit code 1`).

---

## 6. Future Scaling Roadmap

As your network transaction volume, node count, and user base expand, transition along this metric-driven roadmap without architectural rewrites:

```
[Stage 1: $0/mo Free Bootstrap]       [Stage 2: $15 - $35/mo Scaled Prod]       [Stage 3: $150 - $400/mo Enterprise Cluster]
==============================       ===================================       ============================================
* 1x OCI Ampere A1 (4 OCPU/24GB)     * 1x OCI Core Block Producer               * Kubernetes StatefulSets (Multi-Cloud EKS/GKE)
* Cloudflare Pages (Web Wallet)      * 2x Read Replicas (Hetzner NVMe VPS)      * High-Performance NVMe PVC Block Volumes
* Cloudflare Tunnel (RPC Ingress)    * Cloudflare Round-Robin Load Balancer     * Redis Distributed Cache for Immutable Blocks
* 0 - 1,000 active wallets           * Client-side transaction signing (raw)    * Multi-region DNS seeders (UDP port 53)
* Up to 50 P2P peers                 * 1,000 - 50,000 wallets                   * 50,000+ wallets, 100+ req/s sustained
```

### Quantifiable Telemetry Scaling Triggers:
1. **Host RAM Usage**:
   - *Warning Threshold (75% / 18 GB)*: Enable LevelDB block cache compaction.
   - *Critical Scaling Trigger (90% / 21.6 GB)*: Split RPC queries off to dedicated read replicas.
2. **Chainstate Storage**:
   - *Warning Threshold (80% / 160 GB)*: Clean log rotations and temp dumps.
   - *Critical Scaling Trigger (90% / 180 GB)*: Attach dedicated OCI High-Performance Block Volume.
3. **P2P Connected Peers**:
   - When inbound peer count exceeds **64 peers**, configure dedicated sentry nodes to shield the main block producer from direct peer gossip floods.
4. **RPC Latency**:
   - When p95 query latency exceeds **300ms**, deploy a Cloudflare Load Balancer across two read-only RPC nodes.
