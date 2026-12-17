# BlockCore Production Scaling Roadmap

A comprehensive architectural and operational roadmap defining quantifiable scaling triggers, multi-stage infrastructure evolution, cost transition analysis, and actionable migration runbooks for transitioning BlockCore from a $0/month free-tier deployment to an enterprise-grade multi-region blockchain network.

---

## Table of Contents
1. [Quantifiable Resource Triggers & Scaling Thresholds](#1-quantifiable-resource-triggers--scaling-thresholds)
2. [Three-Stage Evolution Architecture](#2-three-stage-evolution-architecture)
   - [Stage 1: Free Tier Bootstrap ($0/month)](#stage-1-free-tier-bootstrap-0month)
   - [Stage 2: Low-Cost Scaled Production ($15 - $35/month)](#stage-2-low-cost-scaled-production-15---35month)
   - [Stage 3: High-Availability Enterprise Cluster ($150 - $400/month)](#stage-3-high-availability-enterprise-cluster-150---400month)
3. [Cost Transition Analysis & Budget Projections](#3-cost-transition-analysis--budget-projections)
4. [Actionable Migration Runbooks](#4-actionable-migration-runbooks)
   - [Runbook A: Transitioning from Stage 1 to Stage 2](#runbook-a-transitioning-from-stage-1-to-stage-2)
   - [Runbook B: Zero-Downtime Chainstate Volume Migration](#runbook-b-zero-downtime-chainstate-volume-migration)
   - [Runbook C: Non-Custodial Browser Signing Transition](#runbook-c-non-custodial-browser-signing-transition)
   - [Runbook D: Transitioning from Stage 2 to Stage 3 (Kubernetes Cluster)](#runbook-d-transitioning-from-stage-2-to-stage-3-kubernetes-cluster)
5. [Disaster Recovery & Data Protection Protocol](#5-disaster-recovery--data-protection-protocol)

---

## 1. Quantifiable Resource Triggers & Scaling Thresholds

Scaling decisions must be governed by quantifiable telemetry rather than arbitrary timelines. The monitoring daemon must track the following system and application metrics against these defined thresholds:

| Telemetry Metric | Normal State (Stage 1 Free) | Warning Threshold | Critical Scaling Trigger | Mandatory Action |
| :--- | :--- | :--- | :--- | :--- |
| **Host RAM Usage** | 2.5 GB – 4.5 GB | **> 18.0 GB** (75% of 24 GB) | **> 21.6 GB** (90% of 24 GB) | Partition RPC read load to dedicated replica instances; reduce LevelDB block cache from 4GB to 1GB. |
| **Disk Storage (Chainstate)** | 5 GB – 30 GB | **> 160 GB** (80% of 200 GB) | **> 180 GB** (90% of 200 GB) | Attach OCI High Performance Volume or execute chainstate migration to NVMe block storage. |
| **Storage IOPS** | 80 – 300 IOPS | **> 2,400 IOPS** (80% cap) | **> 2,800 IOPS** (sustained) | Upgrade Block Volume VPUs (Volume Performance Units) or deploy Redis read-cache. |
| **Egress Bandwidth** | 20 GB – 80 GB / month | **> 7,000 GB** / month | **> 9,000 GB** (90% of 10 TB) | Implement Cloudflare Edge Caching for static RPC responses (`getblock`, `gettransaction`). |
| **Active P2P Peers** | 8 – 16 peers | **> 64 peers** | **> 128 peers** | Increase Asio worker thread pool count; launch standalone regional DNS seeders. |
| **RPC 95th Latency (p95)** | < 35 ms | **> 300 ms** | **> 1,000 ms** | Deploy round-robin RPC load balancer with read-only node replicas. |
| **Mempool Size** | < 1,000 transactions | **> 25,000 txs** | **> 50,000 txs** | Adjust dynamic minimum relay fee; tune mempool expiry policies. |

---

## 2. Three-Stage Evolution Architecture

```
+---------------------------------------------------------------------------------------------------------+
|                                    BLOCKCORE EVOLUTION ARCHITECTURE                                     |
+---------------------------------------------------------------------------------------------------------+

 [STAGE 1: Free Tier Bootstrap]             [STAGE 2: Low-Cost Scaled Production]
   Cost: $0.00 / month                        Cost: $15 - $35 / month
   Capacity: 0 - 1,000 Wallets                Capacity: 1,000 - 20,000 Wallets
                                             
   +------------------------------+           +--------------------+     +------------------------------+
   | Cloudflare Pages Edge CDN    |           | Cloudflare Pages   |     | Cloudflare Load Balancer     |
   | (wallet-ui static export)    |           | (Non-custodial UI) |     | (Round-robin + health checks)|
   +--------------+---------------+           +--------------------+     +--------------+---------------+
                  |                                                                     |
                  | HTTPS Tunnel                                         +--------------+---------------+
                  v                                                      |                              |
   +------------------------------+                                      v                              v
   | OCI Ampere A1 (24GB RAM)     |                        +---------------------------+  +---------------------+
   | - blockcore_node (Consensus) |                        | Master Node (OCI Free)    |  | 2x Read Replicas    |
   | - nginx (Rate-limit proxy)   |                        | - Block validation        |  | (Hetzner CPX21 NVMe)|
   | - cloudflared (Ingress)      |                        | - PoW Mining & Mempool    |  | - Read-only RPC     |
   +------------------------------+                        +---------------------------+  +---------------------+
                                                                        |
                                                                        | [Scale Trigger: Wallets > 20,000]
                                                                        v
                                              [STAGE 3: High-Availability Enterprise Cluster]
                                                Cost: $150 - $400 / month
                                                Capacity: 20,000+ Wallets | Multi-Region
                                             
                                                +-------------------------------------------------------+
                                                | Anycast Global Traffic Manager (Cloudflare Enterprise)|
                                                +---------------------------+---------------------------+
                                                                            |
                                                +---------------------------v---------------------------+
                                                | Kubernetes (K8s) Cluster across 2 Cloud Providers     |
                                                |  - Ingress: Traefik / Nginx Ingress with WAF           |
                                                |  - StatefulSets: blockcore_node with NVMe PVCs        |
                                                |  - Caching Layer: 3-Node Redis Cluster for Blocks     |
                                                |  - Infrastructure: Multi-region DNS Seeders (UDP 53)  |
                                                |  - Telemetry: Prometheus + Grafana + Alertmanager     |
                                                +-------------------------------------------------------+
```

---

### Stage 1: Free Tier Bootstrap ($0/month)

#### Target Profile
- **Active Wallets**: 0 to 1,000 users.
- **Network Peers**: 8 to 50 active P2P nodes.
- **Daily Transactions**: Up to 15,000 transactions/day.
- **Target Monthly Cost**: **$0.00**.

#### Architecture Components
1. **Compute**: Single Oracle Cloud Infrastructure (OCI) Ampere A1 VM.Standard.A1.Flex (4 OCPU ARM64, 24 GB RAM, 200 GB NVMe-backed Block Volume).
2. **Consensus Daemon**: Containerized `blockcore_node` listening on public TCP port 9333 for decentralized P2P gossip, with JSON-RPC bound to `127.0.0.1:8332`.
3. **Ingress & Security**: Cloudflare Tunnel (`cloudflared`) establishing an outbound-only encrypted tunnel from the OCI instance to Cloudflare Edge. Zero open inbound RPC ports on the host.
4. **Web Wallet**: Static export of `wallet-ui` deployed to Cloudflare Pages, with unmetered egress, global edge CDN caching, and automatic SSL.
5. **Reverse Proxy**: Nginx container enforcing 10 req/s rate-limiting, CORS whitelisting, and a 2 MB max payload filter.

---

### Stage 2: Low-Cost Scaled Production ($15 - $35/month)

#### Target Profile
- **Active Wallets**: 1,000 to 20,000 users.
- **Network Peers**: 50 to 250 active P2P nodes.
- **Daily Transactions**: 15,000 to 250,000 transactions/day.
- **Target Monthly Cost**: **$15.00 to $35.00**.

#### Architecture Evolution
1. **Separation of Consensus and Query Roles**:
   - **Master Validation Node (OCI Free Tier)**: Dedicated to block validation, PoW mining, consensus gossip, and mempool synchronization.
   - **Dedicated RPC Query Replicas (Hetzner Cloud / Contabo)**: Two low-cost virtual private servers (e.g. Hetzner CPX21: 3 AMD vCPUs, 4 GB RAM, 80 GB NVMe @ €5.90/mo each ≈ $13/mo total).
   - Replicas join the network as standard P2P peers and serve RPC read queries (`getblockchaininfo`, `getblock`, `gettransaction`, `listunspent`).
2. **Cloudflare Load Balancing ($5/mo add-on)**:
   - Configured with round-robin traffic distribution and automated health checks (`/health` and `getblockchaininfo`).
   - If any replica falls behind in block height or fails health checks, traffic is instantly diverted within 5 seconds without user impact.
3. **Frontend Non-Custodial Transition**:
   - Refactor `wallet-ui` from server-side custody (`sendtoaddress`) to **client-side key derivation and transaction signing** using WebAssembly/WebCrypto.
   - The browser wallet signs transactions locally and broadcasts pre-signed raw hex strings via `sendrawtransaction`.
   - Node RPC servers no longer hold user private keys, completely mitigating server custody liability.

---

### Stage 3: High-Availability Enterprise Cluster ($150 - $400/month)

#### Target Profile
- **Active Wallets**: 20,000+ daily active users.
- **Network Peers**: 250+ full nodes across multiple continents.
- **Daily Transactions**: 250,000+ transactions/day.
- **Target Monthly Cost**: **$150.00 to $400.00**.

#### Architecture Evolution
1. **Container Orchestration (Kubernetes)**:
   - Deployed on managed Kubernetes (Oracle OKE or hybrid Hetzner K3s cluster).
   - Nodes managed as Kubernetes `StatefulSets` with dedicated NVMe CSI StorageClasses.
   - Horizontal Pod Autoscaler (HPA) automatically spins up additional read-only node pods when query latency exceeds 200 ms.
2. **Redis In-Memory Caching Cluster**:
   - Historical blocks and confirmed transactions are cryptographically immutable.
   - A 3-node Redis Sentinel or Redis Cluster caches outputs for `getblock` and `gettransaction`.
   - Cache hit ratio exceeds 92%, offloading over 90% of disk read IOPS from the underlying LevelDB databases.
3. **Multi-Region DNS Seeders**:
   - Standalone `dns-seeder` daemons running on UDP port 53 across 3 continents (North America, Europe, Asia).
   - Automatically crawl the network, filter active honest peers, and return optimal geographical seed addresses to new bootstrapping nodes.
4. **Enterprise Observability & SIEM**:
   - Prometheus operator scraping node metrics (`block_height`, `peer_count`, `mempool_bytes`, `verification_time_ms`).
   - Grafana dashboards with automated alerting to Slack and PagerDuty when block propagation delay exceeds 15 seconds.

---

## 3. Cost Transition Analysis & Budget Projections

| Infrastructure Item | Stage 1: Free Bootstrap | Stage 2: Scaled Production | Stage 3: Enterprise Cluster |
| :--- | :--- | :--- | :--- |
| **Consensus Master VM** | **$0.00** (OCI Always Free) | **$0.00** (OCI Always Free) | $45.00 / mo (Dedicated Node) |
| **RPC Read Replicas** | Included in Master | $13.50 / mo (2x Hetzner CPX21) | $75.00 / mo (K8s Worker Pool) |
| **Block Storage (NVMe)**| **$0.00** (200 GB OCI Free) | $5.00 / mo (Additional volumes) | $40.00 / mo (CSI NVMe Volumes) |
| **Frontend Web Hosting**| **$0.00** (Cloudflare Pages) | **$0.00** (Cloudflare Pages) | **$0.00** (Cloudflare Pages) |
| **DNS, CDN & Ingress** | **$0.00** (Cloudflare Free) | $5.00 / mo (Cloudflare LB) | $25.00 / mo (Cloudflare Pro + LB) |
| **Redis Cache Cluster** | Not required | Not required | $25.00 / mo |
| **DNS Seeders (Port 53)**| Hardcoded IP seeds ($0.00)| $6.00 / mo (Micro VPS) | $15.00 / mo (3x Regional VPS) |
| **Egress Bandwidth** | **$0.00** (10 TB Free) | **$0.00** (Included in Hetzner)| $15.00 / mo (Multi-TB egress) |
| **Estimated Total** | **$0.00 / month** | **$29.50 / month** | **$240.00 / month** |

---

## 4. Actionable Migration Runbooks

### Runbook A: Transitioning from Stage 1 to Stage 2

#### Objective
Add a read-only RPC replica node to offload query traffic without interrupting consensus or P2P synchronization.

#### Step-by-Step Procedure
1. **Provision Replica VPS**:
   - Launch an Ubuntu 24.04 VPS on Hetzner Cloud (CPX21 in Falkenstein or Nuremberg).
   - Install Docker and Docker Compose using the standard setup script in Section 5 of the Deployment Guide.
2. **Snapshot Existing Chainstate from Master Node**:
   ```bash
   # On Master Node (OCI): Create a hot consistent backup of LevelDB
   # Stop node briefly to flush LevelDB memtables
   docker compose -f deploy/docker-compose.prod.yml stop blockcore_node

   # Create compressed chainstate tarball
   sudo tar -czvf /tmp/chainstate-snapshot.tar.gz -C deploy/data/blockcore chain

   # Restart master node immediately (< 30 seconds downtime)
   docker compose -f deploy/docker-compose.prod.yml start blockcore_node
   ```
3. **Transfer Snapshot to Replica Node**:
   ```bash
   # Transfer via encrypted SCP
   scp /tmp/chainstate-snapshot.tar.gz ubuntu@<REPLICA_IP>:/tmp/
   rm /tmp/chainstate-snapshot.tar.gz
   ```
4. **Deploy Replica Node Daemon**:
   ```bash
   # On Replica Node:
   mkdir -p /home/ubuntu/BlockCore/deploy/data/blockcore
   tar -xzvf /tmp/chainstate-snapshot.tar.gz -C /home/ubuntu/BlockCore/deploy/data/blockcore/
   rm /tmp/chainstate-snapshot.tar.gz

   # Configure replica blockcore.conf with master node as seed
   cat << 'EOF' > /home/ubuntu/BlockCore/deploy/data/blockcore/blockcore.conf
   datadir=/data/blockcore
   port=9333
   rpcport=8332
   rpchost=127.0.0.1
   mine=0
   seed=<MASTER_OCI_PUBLIC_IP>:9333
   EOF

   # Start replica stack
   docker compose -f deploy/docker-compose.prod.yml up -d
   ```
5. **Configure Cloudflare Load Balancer Pool**:
   - Add both Master and Replica endpoints to the Cloudflare Load Balancing pool.
   - Set healthcheck interval to 10 seconds checking HTTP `/health`.

---

### Runbook B: Zero-Downtime Chainstate Volume Migration

#### Objective
Expand storage beyond the free 200 GB limit by attaching a new block volume or migrating to an external NVMe mount without database corruption.

#### Step-by-Step Procedure
1. **Attach and Format New Block Volume**:
   ```bash
   # Identify newly attached volume disk identifier
   lsblk
   # Assume new disk is /dev/sdb

   # Format with ext4 filesystem optimized for LevelDB
   sudo mkfs.ext4 -m 1 -O dir_index,extent,sparse_super /dev/sdb

   # Mount to temporary staging directory
   sudo mkdir -p /mnt/blockcore_new
   sudo mount -o noatime,nodiratime,commit=60 /dev/sdb /mnt/blockcore_new
   ```
2. **Initial Sync (Live RSync)**:
   ```bash
   # Copy data while node is still running
   sudo rsync -avh --progress /home/ubuntu/BlockCore/deploy/data/blockcore/ /mnt/blockcore_new/
   ```
3. **Final Cutover (Short Maintenance Window < 1 min)**:
   ```bash
   # Stop node container
   docker compose -f deploy/docker-compose.prod.yml stop blockcore_node

   # Run final synchronization pass for delta changes
   sudo rsync -avh --delete /home/ubuntu/BlockCore/deploy/data/blockcore/ /mnt/blockcore_new/

   # Unmount temporary mount
   sudo umount /mnt/blockcore_new

   # Add permanent entry to /etc/fstab
   UUID=$(sudo blkid -s UUID -o value /dev/sdb)
   echo "UUID=$UUID /home/ubuntu/BlockCore/deploy/data/blockcore ext4 noatime,nodiratime,commit=60 0 2" | sudo tee -a /etc/fstab

   # Mount new volume to permanent location
   sudo mount -a

   # Restart node container
   docker compose -f deploy/docker-compose.prod.yml start blockcore_node
   ```
4. **Verification**:
   ```bash
   docker compose -f deploy/docker-compose.prod.yml logs --tail=50 blockcore_node
   ./scripts/health_check.sh
   ```

---

### Runbook C: Non-Custodial Browser Signing Transition

#### Objective
Transition `wallet-ui` from server-side custody (`sendtoaddress`) to browser-side non-custodial cryptographic signing (`sendrawtransaction`), preparing the platform for open, public, untrusted RPC exposure.

#### Architectural Steps
1. **WASM Cryptography Compilation**:
   - Compile Secp256k1 and Dilithium verification libraries into WebAssembly (`.wasm`) using Emscripten.
   - Integrate the WASM module into `wallet-ui/src/crypto/`.
2. **Client-Side Key Derivation**:
   - The browser wallet creates and stores the 12/24-word BIP39 mnemonic strictly inside browser encrypted IndexedDB / WebCrypto storage.
   - Master node daemon never sees or stores user private keys.
3. **Transaction Construction Flow**:
   - Browser calls `listunspent(address)` to fetch available UTXOs from public RPC.
   - Browser constructs transaction inputs, outputs, and change address locally.
   - Browser signs the transaction hash with the user's private key in WebAssembly.
   - Browser broadcasts the raw transaction hex via `sendrawtransaction(rawHex)`.
4. **Proxy Hardening**:
   - Once all clients use client-side signing, the reverse proxy configuration (`deploy/nginx.conf`) permanently blocks custodial RPC methods (`sendtoaddress`, `generatetoaddress`, `importmnemonic`) with `HTTP 403 Forbidden`, neutralizing server-side wallet drain risks completely.

---

### Runbook D: Transitioning from Stage 2 to Stage 3 (Kubernetes Cluster)

#### Objective
Deploy high-availability Kubernetes manifests with automated pod healing, Redis caching, and continuous horizontal auto-scaling.

#### Key Manifest Specifications
1. **StatefulSet Definition**:
   ```yaml
   apiVersion: apps/v1
   kind: StatefulSet
   metadata:
     name: blockcore-node
     namespace: blockchain
   spec:
     serviceName: "blockcore-rpc"
     replicas: 3
     selector:
       matchLabels:
         app: blockcore-node
     template:
       metadata:
         labels:
           app: blockcore-node
       spec:
         containers:
         - name: node
           image: blockcore/node:latest
           ports:
           - containerPort: 9333
             name: p2p
           - containerPort: 8332
             name: rpc
           volumeMounts:
           - name: chainstate
             mountPath: /data/blockcore
           resources:
             requests:
               memory: "4Gi"
               cpu: "1000m"
             limits:
               memory: "8Gi"
               cpu: "2500m"
     volumeClaimTemplates:
     - metadata:
         name: chainstate
       spec:
         accessModes: [ "ReadWriteOnce" ]
         storageClassName: "hcloud-volumes-nvme"
         resources:
           requests:
             storage: 250Gi
   ```
2. **Redis In-Memory Cache Service**:
   Deploy Redis proxy that intercepts JSON-RPC calls:
   - Methods `getblock` and `gettransaction` query Redis first with key `block:<hash>` or `tx:<hash>`.
   - On cache miss, fetch from `blockcore-rpc` service and store in Redis with infinite TTL (blocks are immutable).
   - Reduces node database disk I/O load by >90%.

---

## 5. Disaster Recovery & Data Protection Protocol

### 5.1 Automated Snapshot Schedule
Implement an automated cron job on the master node to backup wallet keys and block headers nightly to encrypted offsite object storage (e.g. Cloudflare R2 Always Free 10 GB):

```bash
#!/usr/bin/env bash
# /etc/cron.daily/blockcore-backup
set -euo pipefail

BACKUP_DATE=$(date +%Y%m%d_%H%M%S)
BACKUP_DIR="/tmp/blockcore_backup_${BACKUP_DATE}"
mkdir -p "$BACKUP_DIR"

# Backup wallet files and node configuration
cp /home/ubuntu/BlockCore/deploy/data/blockcore/wallet.dat "$BACKUP_DIR/" || true
cp /home/ubuntu/BlockCore/deploy/data/blockcore/blockcore.conf "$BACKUP_DIR/"

# Encrypt archive with GPG
tar -czvf - -C "$BACKUP_DIR" . | gpg --symmetric --batch --passphrase-file /etc/blockcore.pass -o "/var/backups/blockcore_backup_${BACKUP_DATE}.tar.gz.gpg"

# Sync to Cloudflare R2 bucket via rclone (10 GB free)
rclone copy "/var/backups/blockcore_backup_${BACKUP_DATE}.tar.gz.gpg" r2:blockcore-backups/

# Cleanup local temporary files older than 7 days
rm -rf "$BACKUP_DIR"
find /var/backups/ -name "blockcore_backup_*.gpg" -mtime +7 -delete
```

### 5.2 Chain Corruption Recovery Procedure
In the event of an abrupt power loss causing LevelDB journal corruption:
1. Stop the node: `docker compose -f deploy/docker-compose.prod.yml stop blockcore_node`
2. Remove corrupted LevelDB locks: `rm -f deploy/data/blockcore/chain/LOCK`
3. If corruption persists:
   - Restore the latest verified snapshot from an honest peer or replica node.
   - Run node with `-reindex` equivalent to rebuild the chainstate from block data files.

---
*BlockCore Infrastructure Scaling Roadmap — Architecture & Production Operations Guide.*
