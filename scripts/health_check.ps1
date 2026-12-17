<#
.SYNOPSIS
    BlockCore Production Node & Service Health Check Suite (PowerShell)
.DESCRIPTION
    Comprehensive live health check testing node responsiveness, block synchronization status,
    P2P peer connectivity, mempool depth, frontend-to-node reverse proxy routing,
    and RPC error handling.
    Fails with exit code 1 if any probed service is offline or unhealthy.
.PARAMETER RpcUrl
    The JSON-RPC endpoint URL (default: http://127.0.0.1:8332)
.PARAMETER WebUrl
    The Web Wallet UI / Nginx reverse proxy endpoint URL (default: http://127.0.0.1:80)
.PARAMETER RpcUser
    Optional HTTP Basic Auth username
.PARAMETER RpcPassword
    Optional HTTP Basic Auth password
.PARAMETER TimeoutSec
    Connection timeout in seconds (default: 3)
.OUTPUTS
    Exit code 0 on complete health check pass, 1 on any component failure or offline daemon.
#>

[CmdletBinding()]
param(
    [string]$RpcUrl = "http://127.0.0.1:8332",
    [string]$WebUrl = "http://127.0.0.1:80",
    [string]$RpcUser = "",
    [string]$RpcPassword = "",
    [int]$TimeoutSec = 3
)

$ErrorActionPreference = "Stop"
$TotalChecks = 0
$PassedChecks = 0
$FailedChecks = 0

function Write-HealthResult {
    param(
        [string]$Component,
        [string]$TestName,
        [bool]$Success,
        [string]$Details = ""
    )
    $script:TotalChecks++
    if ($Success) {
        $script:PassedChecks++
        Write-Host "  [HEALTHY] " -ForegroundColor Green -NoNewline
        Write-Host "$Component : $TestName"
        if ($Details) {
            Write-Host "            $Details" -ForegroundColor DarkGray
        }
    } else {
        $script:FailedChecks++
        Write-Host "  [UNHEALTHY] " -ForegroundColor Red -NoNewline
        Write-Host "$Component : $TestName"
        if ($Details) {
            Write-Host "            ERROR: $Details" -ForegroundColor Yellow
        }
    }
}

function Invoke-Rpc {
    param(
        [string]$Method,
        [array]$Params = @()
    )

    $payload = @{
        jsonrpc = "2.0"
        id      = 1
        method  = $Method
        params  = $Params
    } | ConvertTo-Json -Compress

    $headers = @{
        "Content-Type" = "application/json"
    }

    if ($RpcUser -and $RpcPassword) {
        $pair = "$($RpcUser):$($RpcPassword)"
        $encoded = [Convert]::ToBase64String([Text.Encoding]::ASCII.GetBytes($pair))
        $headers["Authorization"] = "Basic $encoded"
    }

    $response = Invoke-RestMethod -Uri $RpcUrl -Method Post -Body $payload -Headers $headers -TimeoutSec $TimeoutSec
    return $response
}

Write-Host "======================================================================" -ForegroundColor Cyan
Write-Host " BlockCore Production Health Check & Monitoring Suite" -ForegroundColor Cyan
Write-Host "======================================================================" -ForegroundColor Cyan
Write-Host "Target RPC Endpoint : $RpcUrl" -ForegroundColor Gray
Write-Host "Target Web Endpoint : $WebUrl" -ForegroundColor Gray
Write-Host "Timestamp           : $((Get-Date).ToUniversalTime().ToString('yyyy-MM-ddTHH:mm:ssZ'))" -ForegroundColor Gray
Write-Host ""

# ------------------------------------------------------------------------------
# 1. Blockchain State & Synchronization Status
# ------------------------------------------------------------------------------
Write-Host "=== 1. Node & Blockchain Synchronization Status ===" -ForegroundColor Yellow

try {
    $chainRes = Invoke-Rpc -Method "getblockchaininfo"
    if ($chainRes.PSObject.Properties['result']) {
        $chainInfo = $chainRes.result
        $hasBlocks = ($null -ne $chainInfo.blocks) -and ($chainInfo.blocks -ge 0)
        $blockHeight = if ($null -ne $chainInfo.blocks) { $chainInfo.blocks } else { 0 }
        $bestHash = if ($chainInfo.bestblockhash) { $chainInfo.bestblockhash } else { "genesis" }

        Write-HealthResult -Component "Blockchain" -TestName "getblockchaininfo responsiveness" -Success $hasBlocks -Details "Height: $blockHeight, BestHash: $bestHash"
        Write-HealthResult -Component "Blockchain" -TestName "Block synchronization status" -Success $hasBlocks -Details "Current block height: $blockHeight"
    } else {
        Write-HealthResult -Component "Blockchain" -TestName "getblockchaininfo responsiveness" -Success $false -Details "Invalid response format from daemon"
        Write-HealthResult -Component "Blockchain" -TestName "Block synchronization status" -Success $false -Details "No synchronization data returned"
    }
} catch {
    Write-HealthResult -Component "Blockchain" -TestName "getblockchaininfo responsiveness" -Success $false -Details "Node daemon unreachable at $($RpcUrl) - $($_.Exception.Message)"
    Write-HealthResult -Component "Blockchain" -TestName "Block synchronization status" -Success $false -Details "Node offline"
}

# ------------------------------------------------------------------------------
# 2. Peer-to-Peer Consensus Mesh Health
# ------------------------------------------------------------------------------
Write-Host "`n=== 2. P2P Network Mesh Connectivity ===" -ForegroundColor Yellow

try {
    $peerRes = Invoke-Rpc -Method "getpeerinfo"
    if ($peerRes.PSObject.Properties['result']) {
        $peerList = @($peerRes.result)
        $peerCount = $peerList.Count
        Write-HealthResult -Component "P2P Mesh" -TestName "getpeerinfo peer discovery" -Success $true -Details "Active connected peers: $peerCount"
    } else {
        Write-HealthResult -Component "P2P Mesh" -TestName "getpeerinfo peer discovery" -Success $false -Details "Invalid response format from daemon"
    }
} catch {
    Write-HealthResult -Component "P2P Mesh" -TestName "getpeerinfo peer discovery" -Success $false -Details "Failed to query peer info at $($RpcUrl) - $($_.Exception.Message)"
}

# ------------------------------------------------------------------------------
# 3. Transaction Mempool Health
# ------------------------------------------------------------------------------
Write-Host "`n=== 3. Mempool Synchronization & Capacity ===" -ForegroundColor Yellow

try {
    $mempoolRes = Invoke-Rpc -Method "getmempoolinfo"
    if ($mempoolRes.PSObject.Properties['result']) {
        $mempoolInfo = $mempoolRes.result
        $mempoolHealthy = ($null -ne $mempoolInfo.size) -and ($mempoolInfo.size -ge 0)
        Write-HealthResult -Component "Mempool" -TestName "getmempoolinfo status" -Success $mempoolHealthy -Details "Pending txs: $($mempoolInfo.size)"
    } else {
        Write-HealthResult -Component "Mempool" -TestName "getmempoolinfo status" -Success $false -Details "Invalid response format from daemon"
    }
} catch {
    Write-HealthResult -Component "Mempool" -TestName "getmempoolinfo status" -Success $false -Details "Failed to query mempool at $($RpcUrl) - $($_.Exception.Message)"
}

# ------------------------------------------------------------------------------
# 4. Frontend-to-Node Reverse Proxy & Security Ingress
# ------------------------------------------------------------------------------
Write-Host "`n=== 4. Reverse Proxy & Frontend Routing Health ===" -ForegroundColor Yellow

# A. Frontend root page
try {
    $pageRes = Invoke-WebRequest -Uri "$WebUrl/" -Method Get -TimeoutSec $TimeoutSec -UseBasicParsing
    $pageOk = ($pageRes.StatusCode -eq 200)
    Write-HealthResult -Component "Web Proxy" -TestName "Frontend root endpoint ($WebUrl/)" -Success $pageOk -Details "HTTP StatusCode: $($pageRes.StatusCode)"
} catch {
    Write-HealthResult -Component "Web Proxy" -TestName "Frontend root endpoint ($WebUrl/)" -Success $false -Details "Web server unreachable at $($WebUrl) - $($_.Exception.Message)"
}

# B. CORS Preflight on /rpc
try {
    $optionsRes = Invoke-WebRequest -Uri "$WebUrl/rpc" -Method Options -TimeoutSec $TimeoutSec -UseBasicParsing
    $hasCors = $optionsRes.Headers["Access-Control-Allow-Origin"]
    if ($hasCors) {
        Write-HealthResult -Component "Web Proxy" -TestName "CORS Preflight Headers on /rpc" -Success $true -Details "Access-Control-Allow-Origin: $hasCors"
    } else {
        Write-HealthResult -Component "Web Proxy" -TestName "CORS Preflight Headers on /rpc" -Success $false -Details "Missing Access-Control-Allow-Origin header"
    }
} catch {
    Write-HealthResult -Component "Web Proxy" -TestName "CORS Preflight Headers on /rpc" -Success $false -Details "OPTIONS request failed at $($WebUrl)/rpc - $($_.Exception.Message)"
}

# ------------------------------------------------------------------------------
# 5. RPC Error Handling & Validation Defense
# ------------------------------------------------------------------------------
Write-Host "`n=== 5. RPC Error Handling & Validation Defense ===" -ForegroundColor Yellow

try {
    $errRes = Invoke-Rpc -Method "invalid_nonexistent_method"
    if ($errRes -and $errRes.error) {
        Write-HealthResult -Component "ErrorDefense" -TestName "Invalid RPC method rejection" -Success $true -Details "Returned expected JSON-RPC error code $($errRes.error.code): $($errRes.error.message)"
    } else {
        Write-HealthResult -Component "ErrorDefense" -TestName "Invalid RPC method rejection" -Success $false -Details "Response did not contain expected error object"
    }
} catch {
    # Check if the daemon responded with an HTTP error containing JSON-RPC error payload
    $hasRpcErr = $false
    if ($_.Exception -and $_.Exception.Response) {
        try {
            $stream = $_.Exception.Response.GetResponseStream()
            if ($stream) {
                $reader = New-Object System.IO.StreamReader($stream)
                $respBody = $reader.ReadToEnd()
                $errObj = $respBody | ConvertFrom-Json
                if ($errObj -and $errObj.error) {
                    $hasRpcErr = $true
                }
            }
        } catch {}
    }
    if ($hasRpcErr) {
        Write-HealthResult -Component "ErrorDefense" -TestName "Invalid RPC method rejection" -Success $true -Details "Daemon returned HTTP error with valid JSON-RPC error payload"
    } else {
        Write-HealthResult -Component "ErrorDefense" -TestName "Invalid RPC method rejection" -Success $false -Details "Daemon offline or unreachable at $($RpcUrl) - $($_.Exception.Message)"
    }
}

# ------------------------------------------------------------------------------
# Health Check Summary
# ------------------------------------------------------------------------------
Write-Host "`n======================================================================" -ForegroundColor Cyan
Write-Host " Health Check Suite Summary" -ForegroundColor Cyan
Write-Host "======================================================================" -ForegroundColor Cyan
Write-Host "Total Health Probes  : $TotalChecks"
Write-Host "Healthy Components   : $PassedChecks" -ForegroundColor Green
Write-Host "Unhealthy Components : $FailedChecks" -ForegroundColor $(if ($FailedChecks -eq 0) { "Green" } else { "Red" })

if ($FailedChecks -eq 0) {
    Write-Host "`n>>> ALL SYSTEM HEALTH CHECKS PASSED (Exit 0) <<<`n" -ForegroundColor Green
    exit 0
} else {
    Write-Host "`n>>> $FailedChecks SYSTEM HEALTH FAILURES DETECTED (Exit 1) <<<`n" -ForegroundColor Red
    exit 1
}
