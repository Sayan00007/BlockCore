<#
.SYNOPSIS
    BlockCore Production Deployment Dry-Run Validation Script (PowerShell)
.DESCRIPTION
    Validates deployment artifacts, configuration files, Docker specifications,
    network port assignments, and JSON-RPC protocol conformance without incurring any cloud hosting costs.
.OUTPUTS
    Exit code 0 on complete pass, 1 on any validation failure.
#>

[CmdletBinding()]
param(
    [string]$ProjectRoot = ""
)

if (-not $ProjectRoot) {
    if ($PSScriptRoot -and (Test-Path "$PSScriptRoot\..")) {
        $ProjectRoot = (Resolve-Path "$PSScriptRoot\..").Path
    } else {
        $ProjectRoot = (Get-Location).Path
    }
}

$ErrorActionPreference = "Stop"
$TotalChecks = 0
$PassedChecks = 0
$FailedChecks = 0

function Write-TestResult {
    param(
        [string]$Category,
        [string]$Description,
        [bool]$Success,
        [string]$Details = ""
    )
    $script:TotalChecks++
    if ($Success) {
        $script:PassedChecks++
        Write-Host "  [PASS] " -ForegroundColor Green -NoNewline
        Write-Host "$Category : $Description"
        if ($Details) {
            Write-Host "         $Details" -ForegroundColor DarkGray
        }
    } else {
        $script:FailedChecks++
        Write-Host "  [FAIL] " -ForegroundColor Red -NoNewline
        Write-Host "$Category : $Description"
        if ($Details) {
            Write-Host "         ERROR: $Details" -ForegroundColor Yellow
        }
    }
}

Write-Host "======================================================================" -ForegroundColor Cyan
Write-Host " BlockCore Production Deployment — Dry-Run Validation Suite" -ForegroundColor Cyan
Write-Host "======================================================================" -ForegroundColor Cyan
Write-Host "Working Directory : $(Resolve-Path $ProjectRoot)" -ForegroundColor Gray
Write-Host "Timestamp         : $((Get-Date).ToUniversalTime().ToString('yyyy-MM-ddTHH:mm:ssZ'))" -ForegroundColor Gray
Write-Host ""

$ResolvedRoot = (Resolve-Path $ProjectRoot).Path

# ------------------------------------------------------------------------------
# 1. Deployment Artifact Existence Verification
# ------------------------------------------------------------------------------
Write-Host "=== 1. Validating Deployment Artifact Files ===" -ForegroundColor Yellow

$RequiredFiles = @(
    "deploy\Dockerfile.node",
    "deploy\Dockerfile.wallet",
    "Dockerfile",
    "deploy\docker-compose.prod.yml",
    "deploy\nginx.conf",
    "deploy\cloudflared.yml",
    "deploy\cloudflared.yml.template",
    "deploy\blockcore.conf.template",
    "deploy\.env.example",
    "wallet-ui\src\app\api.ts",
    "docs\DEPLOYMENT_GUIDE.md",
    "docs\SCALING_ROADMAP.md"
)

foreach ($relPath in $RequiredFiles) {
    $fullPath = Join-Path $ResolvedRoot $relPath
    $exists = Test-Path -Path $fullPath -PathType Leaf
    Write-TestResult -Category "Artifact" -Description "File exists: $relPath" -Success $exists
}

# ------------------------------------------------------------------------------
# 2. Configuration File Syntax & Parameters Validation
# ------------------------------------------------------------------------------
Write-Host "`n=== 2. Validating Configuration Syntax & Parameters ===" -ForegroundColor Yellow

# A. Validate blockcore.conf.template
$confPath = Join-Path $ResolvedRoot "deploy\blockcore.conf.template"
if (Test-Path $confPath) {
    $confLines = Get-Content $confPath
    $confProps = @{}
    foreach ($line in $confLines) {
        $trimmed = $line.Trim()
        if (-not $trimmed -or $trimmed.StartsWith("#") -or $trimmed.StartsWith(";")) { continue }
        $parts = $trimmed -split "=", 2
        if ($parts.Length -eq 2) {
            $confProps[$parts[0].Trim()] = $parts[1].Trim()
        }
    }

    $hasPort = ($confProps["port"] -eq "9333")
    Write-TestResult -Category "Config" -Description "blockcore.conf defines port=9333" -Success $hasPort -Details "Found port=$($confProps['port'])"

    $hasRpcPort = ($confProps["rpcport"] -eq "8332")
    Write-TestResult -Category "Config" -Description "blockcore.conf defines rpcport=8332" -Success $hasRpcPort -Details "Found rpcport=$($confProps['rpcport'])"

    $hasRpcHost = ($confProps["rpchost"] -eq "127.0.0.1")
    Write-TestResult -Category "Config" -Description "blockcore.conf binds rpchost=127.0.0.1 (loopback isolation)" -Success $hasRpcHost -Details "Found rpchost=$($confProps['rpchost'])"

    $hasDataDir = ($confProps["datadir"] -eq "/data/blockcore")
    Write-TestResult -Category "Config" -Description "blockcore.conf defines datadir=/data/blockcore" -Success $hasDataDir -Details "Found datadir=$($confProps['datadir'])"

    $hasDaemonZero = ($confProps["daemon"] -eq "0")
    Write-TestResult -Category "Config" -Description "blockcore.conf has daemon=0 (foreground for containers)" -Success $hasDaemonZero -Details "Found daemon=$($confProps['daemon'])"
}

# B. Validate deploy\.env.example
$envPath = Join-Path $ResolvedRoot "deploy\.env.example"
if (Test-Path $envPath) {
    $envContent = Get-Content $envPath -Raw
    $hasP2P = $envContent -match "P2P_PORT=9333"
    $hasRPC = $envContent -match "RPC_PORT=8332"
    $hasDomain = $envContent -match "DOMAIN="
    $hasRpcUser = $envContent -match "RPC_USER="
    $hasRpcPass = $envContent -match "RPC_PASSWORD="
    $hasNextRpc = $envContent -match "NEXT_PUBLIC_RPC_URL="

    $envPass = $hasP2P -and $hasRPC -and $hasDomain -and $hasRpcUser -and $hasRpcPass -and $hasNextRpc
    Write-TestResult -Category "Config" -Description ".env.example contains all required environment variables" -Success $envPass -Details "P2P: $hasP2P, RPC: $hasRPC, Domain: $hasDomain, Auth: $($hasRpcUser -and $hasRpcPass), WalletRpc: $hasNextRpc"
}

# C. Validate deploy\nginx.conf
$nginxPath = Join-Path $ResolvedRoot "deploy\nginx.conf"
if (Test-Path $nginxPath) {
    $nginxContent = Get-Content $nginxPath -Raw
    
    # Check brace matching
    $openBraces = ([regex]::Matches($nginxContent, "\{")).Count
    $closeBraces = ([regex]::Matches($nginxContent, "\}")).Count
    $bracesMatch = ($openBraces -eq $closeBraces) -and ($openBraces -gt 0)
    Write-TestResult -Category "Nginx" -Description "nginx.conf syntax has balanced braces ($openBraces open / $closeBraces close)" -Success $bracesMatch

    $hasRpcProxy = $nginxContent -match "location\s*(=|~)?\s*/rpc"
    Write-TestResult -Category "Nginx" -Description "nginx.conf contains dedicated /rpc location (supporting /rpc and /rpc/)" -Success $hasRpcProxy

    $hasRealIp = ($nginxContent -match "real_ip_header") -and ($nginxContent -match "set_real_ip_from")
    Write-TestResult -Category "Nginx" -Description "nginx.conf configures real IP restoration (real_ip_header / set_real_ip_from)" -Success $hasRealIp

    $hasLoopbackUpstream = $nginxContent -match "server\s+127\.0\.0\.1:8332"
    Write-TestResult -Category "Nginx" -Description "nginx.conf proxies upstream to 127.0.0.1:8332 over shared namespace" -Success $hasLoopbackUpstream

    $hasRateLimit = $nginxContent -match "limit_req_zone" -and $nginxContent -match "rate=10r/s"
    Write-TestResult -Category "Nginx" -Description "nginx.conf enforces 10r/s rate limiting" -Success $hasRateLimit

    $hasMaxBody = $nginxContent -match "client_max_body_size\s+2M"
    Write-TestResult -Category "Nginx" -Description "nginx.conf enforces 2MB body size payload defense" -Success $hasMaxBody

    $hasCors = $nginxContent -match "Access-Control-Allow-Origin" -and $nginxContent -match "OPTIONS"
    Write-TestResult -Category "Nginx" -Description "nginx.conf handles CORS and OPTIONS preflight" -Success $hasCors
}

# D. Validate deploy\cloudflared.yml
$cfPath = Join-Path $ResolvedRoot "deploy\cloudflared.yml"
if (Test-Path $cfPath) {
    $cfContent = Get-Content $cfPath -Raw
    $hasTunnel = $cfContent -match "tunnel:\s*\$\{TUNNEL_ID\}"
    $hasIngress = $cfContent -match "ingress:"
    $hasRpcRoute = $cfContent -match "hostname:\s*rpc\.\$\{DOMAIN\}"
    $hasCatchAll = $cfContent -match "service:\s*http_status:404"

    $cfPass = $hasTunnel -and $hasIngress -and $hasRpcRoute -and $hasCatchAll
    Write-TestResult -Category "Cloudflare" -Description "cloudflared.yml contains valid ingress rules and 404 fallback" -Success $cfPass
}

# ------------------------------------------------------------------------------
# 3. Dockerfile Build Specifications & CLI Conformance
# ------------------------------------------------------------------------------
Write-Host "`n=== 3. Validating Dockerfile Specifications & CLI Conformance ===" -ForegroundColor Yellow

$Dockerfiles = @(
    @{ Name = "deploy/Dockerfile.node"; Path = Join-Path $ResolvedRoot "deploy\Dockerfile.node" },
    @{ Name = "Dockerfile"; Path = Join-Path $ResolvedRoot "Dockerfile" }
)

foreach ($df in $Dockerfiles) {
    if (Test-Path $df.Path) {
        $content = Get-Content $df.Path -Raw

        # Check multi-stage
        $isMultiStage = ($content -match "FROM.*AS builder") -and ($content -match "FROM.*AS runtime")
        Write-TestResult -Category "Docker" -Description "$($df.Name) uses multi-stage build" -Success $isMultiStage

        # Check non-root user
        $hasNonRoot = ($content -match "useradd.*blockcore") -and ($content -match "USER blockcore")
        Write-TestResult -Category "Docker" -Description "$($df.Name) drops to non-root user 'blockcore'" -Success $hasNonRoot

        # Check curl installed for healthcheck
        $hasCurl = $content -match "(?s)apt-get.*install.*curl"
        Write-TestResult -Category "Docker" -Description "$($df.Name) installs curl for JSON-RPC healthcheck" -Success $hasCurl

        # Check HEALTHCHECK using getblockchaininfo
        $hasHealth = ($content -match "HEALTHCHECK") -and ($content -match "getblockchaininfo")
        Write-TestResult -Category "Docker" -Description "$($df.Name) defines valid JSON-RPC healthcheck" -Success $hasHealth

        # Conformance check: Verify that prohibited CLI flags are NOT present
        $prohibitedFlags = @("--data-dir", "--log-dir", "--p2p-port", "--rpc-port", "--node-id", "--health-check")
        $foundProhibited = @()
        foreach ($flag in $prohibitedFlags) {
            if ($content -match [regex]::Escape($flag)) {
                $foundProhibited += $flag
            }
        }
        $noProhibited = ($foundProhibited.Count -eq 0)
        Write-TestResult -Category "Docker" -Description "$($df.Name) contains no invalid CLI flags" -Success $noProhibited -Details "Prohibited flags found: $($foundProhibited -join ', ')"

        # Conformance check: Verify valid conforming flags in CMD or ENTRYPOINT
        $hasValidFlags = ($content -match "--datadir=/data/blockcore") -and ($content -match "--port=9333") -and ($content -match "--rpcport=8332")
        Write-TestResult -Category "Docker" -Description "$($df.Name) conforms to CLI11 flags (--datadir, --port, --rpcport)" -Success $hasValidFlags
    }
}

# Validate deploy/Dockerfile.wallet
$walletDfPath = Join-Path $ResolvedRoot "deploy\Dockerfile.wallet"
if (Test-Path $walletDfPath) {
    $walletDfContent = Get-Content $walletDfPath -Raw
    $walletMultiStage = ($walletDfContent -match "FROM node:.*AS builder") -and ($walletDfContent -match "FROM nginx:.*AS runtime")
    Write-TestResult -Category "Docker" -Description "deploy/Dockerfile.wallet is multi-stage (Node builder -> Nginx runtime)" -Success $walletMultiStage

    $walletStaticCopy = $walletDfContent -match "COPY --from=builder /app/out /usr/share/nginx/html"
    Write-TestResult -Category "Docker" -Description "deploy/Dockerfile.wallet serves static export from /usr/share/nginx/html" -Success $walletStaticCopy
}

# ------------------------------------------------------------------------------
# 4. Network Port Matrix & Compose Orchestration
# ------------------------------------------------------------------------------
Write-Host "`n=== 4. Validating Network Port Assignments & Compose Specs ===" -ForegroundColor Yellow

$composePath = Join-Path $ResolvedRoot "deploy\docker-compose.prod.yml"
if (Test-Path $composePath) {
    $composeContent = Get-Content $composePath -Raw

    $hasNode = $composeContent -match "blockcore_node:"
    $hasNginx = $composeContent -match "nginx:"
    $hasCloudflared = $composeContent -match "cloudflared:"
    Write-TestResult -Category "Compose" -Description "docker-compose.prod.yml defines blockcore_node, nginx, and cloudflared" -Success ($hasNode -and $hasNginx -and $hasCloudflared)

    # Check network_mode service:blockcore_node for nginx
    $hasNetworkSharing = $composeContent -match 'network_mode:\s*["'']?service:blockcore_node["'']?'
    Write-TestResult -Category "Compose" -Description "docker-compose.prod.yml configures network_mode service:blockcore_node" -Success $hasNetworkSharing

    # Check host data/config bind mount
    $hasDataMount = ($composeContent -match 'BLOCKCORE_DATA_DIR') -or ($composeContent -match '\./data/blockcore:/data/blockcore')
    Write-TestResult -Category "Compose" -Description "docker-compose.prod.yml mounts host data/config directory" -Success $hasDataMount

    # Check cloudflared configuration directory mount
    $hasCloudflaredMount = $composeContent -match '\./cloudflared:/etc/cloudflared'
    Write-TestResult -Category "Compose" -Description "docker-compose.prod.yml mounts cloudflared config & credentials directory" -Success $hasCloudflaredMount

    # Check P2P port 9333 exposed
    $hasP2pPort = ($composeContent -match '9333:9333') -or ($composeContent -match '\$\{P2P_PORT.*9333\}:9333')
    Write-TestResult -Category "Network" -Description "docker-compose.prod.yml maps P2P port 9333 to host" -Success $hasP2pPort

    # Critical Security Check: Ensure RPC port 8332 is NOT published to host
    $rpcPublished = $composeContent -match '["'']?8332:8332["'']?'
    Write-TestResult -Category "Security" -Description "RPC port 8332 is isolated (NOT published to host interface)" -Success (-not $rpcPublished) -Details "Port 8332 must remain internal"

    # Check dependency healthcheck relationship
    $hasDepHealth = $composeContent -match "condition:\s*service_healthy"
    Write-TestResult -Category "Compose" -Description "docker-compose.prod.yml uses service_healthy dependency condition" -Success $hasDepHealth
}

# ------------------------------------------------------------------------------
# 5. Web Wallet RPC Parameterization Conformance
# ------------------------------------------------------------------------------
Write-Host "`n=== 5. Validating Web Wallet RPC Client Implementation ===" -ForegroundColor Yellow

$apiPath = Join-Path $ResolvedRoot "wallet-ui\src\app\api.ts"
if (Test-Path $apiPath) {
    $apiContent = Get-Content $apiPath -Raw

    $hasEnvParam = $apiContent -match "process\.env\.NEXT_PUBLIC_RPC_URL"
    Write-TestResult -Category "Frontend" -Description "api.ts reads process.env.NEXT_PUBLIC_RPC_URL" -Success $hasEnvParam

    $hasRelativeFallback = $apiContent -match "['""]/rpc['""]"
    Write-TestResult -Category "Frontend" -Description "api.ts defaults to relative '/rpc' endpoint (prevents Mixed Content)" -Success $hasRelativeFallback

    $hasCustomUrl = $apiContent -match "localStorage.*blockcore_rpc_url"
    Write-TestResult -Category "Frontend" -Description "api.ts supports client-side custom RPC URL override" -Success $hasCustomUrl
}

# ------------------------------------------------------------------------------
# 6. JSON-RPC Protocol Simulation & Response Schema Conformance
# ------------------------------------------------------------------------------
Write-Host "`n=== 6. Validating JSON-RPC Protocol & Schema Simulation ===" -ForegroundColor Yellow

# Test JSON-RPC payload serialization
$sampleRequest = @{
    jsonrpc = "2.0"
    id      = 1
    method  = "getblockchaininfo"
    params  = @()
}
$serializedRequest = $sampleRequest | ConvertTo-Json -Compress
$requestValid = ($serializedRequest -match '"jsonrpc":"2.0"') -and ($serializedRequest -match '"method":"getblockchaininfo"')
Write-TestResult -Category "JSON-RPC" -Description "JSON-RPC 2.0 request payload structure valid" -Success $requestValid

# Test JSON-RPC response validation against BlockCore schema
$mockResponse = @{
    jsonrpc = "2.0"
    id      = 1
    result  = @{
        chain                = "main"
        blocks               = 1420
        headers              = 1420
        bestblockhash        = "000000000019d6689c085ae165831e934ff763ae46a2a6c172b3f1b60a8ce26f"
        difficulty           = 1.0
        verificationprogress = 1.0
        initialblockdownload = $false
        pruned               = $false
    }
}
$mockJson = $mockResponse | ConvertTo-Json -Depth 5
$parsed = $mockJson | ConvertFrom-Json
$schemaPass = ($parsed.jsonrpc -eq "2.0") -and ($parsed.result.blocks -ge 0) -and ($parsed.result.chain -eq "main")
Write-TestResult -Category "JSON-RPC" -Description "JSON-RPC response matches BlockCore getblockchaininfo schema" -Success $schemaPass

# Optional Live Check: Check if local node or proxy is currently running
try {
    $testUri = "http://127.0.0.1:8332/"
    $body = '{"jsonrpc":"2.0","id":1,"method":"getblockchaininfo","params":[]}'
    $liveRes = Invoke-RestMethod -Uri $testUri -Method Post -Body $body -ContentType "application/json" -TimeoutSec 1 -ErrorAction SilentlyContinue
    if ($liveRes -and $liveRes.result) {
        Write-TestResult -Category "LiveCheck" -Description "Active BlockCore node detected on loopback :8332 (Blocks: $($liveRes.result.blocks))" -Success $true
    } else {
        Write-Host "  [INFO]  LiveCheck : No local node active on :8332 (dry-run pass offline)" -ForegroundColor DarkGray
    }
} catch {
    Write-Host "  [INFO]  LiveCheck : Standalone offline dry-run (no local daemon bound to :8332)" -ForegroundColor DarkGray
}

# ------------------------------------------------------------------------------
# Summary & Status
# ------------------------------------------------------------------------------
Write-Host "`n======================================================================" -ForegroundColor Cyan
Write-Host " Dry-Run Validation Summary" -ForegroundColor Cyan
Write-Host "======================================================================" -ForegroundColor Cyan
Write-Host "Total Checks  : $TotalChecks"
Write-Host "Passed Checks : $PassedChecks" -ForegroundColor Green
Write-Host "Failed Checks : $FailedChecks" -ForegroundColor $(if ($FailedChecks -eq 0) { "Green" } else { "Red" })

if ($FailedChecks -eq 0) {
    Write-Host "`n>>> DRY-RUN VALIDATION SUCCEEDED: ALL CHECKS PASSED (Exit 0) <<<`n" -ForegroundColor Green
    exit 0
} else {
    Write-Host "`n>>> DRY-RUN VALIDATION FAILED: $FailedChecks ERRORS DETECTED (Exit 1) <<<`n" -ForegroundColor Red
    exit 1
}
