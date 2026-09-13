// API helper for JSON-RPC
const API_URL = 'http://127.0.0.1:8332/';
let rpcId = 1;

async function rpcCall(method, params = []) {
    try {
        const response = await fetch(API_URL, {
            method: 'POST',
            headers: {
                'Content-Type': 'application/json'
            },
            body: JSON.stringify({
                jsonrpc: "2.0",
                method: method,
                params: params,
                id: rpcId++
            })
        });

        const data = await response.json();
        
        if (data.error) {
            throw new Error(data.error.message || JSON.stringify(data.error));
        }
        
        return data.result;
    } catch (error) {
        console.error(`RPC Error (${method}):`, error);
        throw error;
    }
}

// Tab Navigation Logic
const navBtns = document.querySelectorAll('.nav-btn');
const tabContents = document.querySelectorAll('.tab-content');

navBtns.forEach(btn => {
    btn.addEventListener('click', () => {
        // Remove active class from all
        navBtns.forEach(b => b.classList.remove('active'));
        tabContents.forEach(t => t.classList.remove('active'));
        
        // Add active to clicked
        btn.classList.add('active');
        const tabId = btn.getAttribute('data-tab');
        document.getElementById(tabId).classList.add('active');

        // Trigger tab-specific refresh if needed
        if (tabId === 'dashboard') refreshDashboard();
        if (tabId === 'wallet') refreshWallet();
        if (tabId === 'explorer') refreshPeers();
    });
});

// Utility to show result messages
function showResult(elementId, message, isSuccess = true) {
    const el = document.getElementById(elementId);
    el.textContent = message;
    el.className = `result-box ${isSuccess ? 'success' : 'error'}`;
    el.classList.remove('hidden');
    
    // Auto hide after 10s
    setTimeout(() => {
        el.classList.add('hidden');
    }, 10000);
}

// --- Dashboard Logic ---
async function refreshDashboard() {
    try {
        const info = await rpcCall('getblockchaininfo');
        document.getElementById('dash-blocks').textContent = info.blocks;
        document.getElementById('dash-besthash').textContent = info.bestblockhash || 'Genesis';
        document.getElementById('node-status').textContent = 'Node Online';
        document.querySelector('.dot').classList.add('pulsing');
        document.querySelector('.dot').style.backgroundColor = 'var(--success)';
    } catch (e) {
        document.getElementById('node-status').textContent = 'Node Offline';
        document.querySelector('.dot').classList.remove('pulsing');
        document.querySelector('.dot').style.backgroundColor = 'var(--error)';
    }

    try {
        const peers = await rpcCall('getpeerinfo');
        document.getElementById('dash-peers').textContent = peers.length;
    } catch (e) {
        // Ignored
    }
}

// --- Wallet Logic ---
async function refreshWallet() {
    try {
        const balance = await rpcCall('getbalance');
        document.getElementById('wallet-balance').textContent = balance;
    } catch (e) {
        console.error("Failed to fetch balance");
    }
}

document.getElementById('btn-new-address').addEventListener('click', async () => {
    try {
        const address = await rpcCall('getnewaddress');
        showResult('new-address-result', `New Address: ${address}`, true);
    } catch (e) {
        showResult('new-address-result', `Error: ${e.message}`, false);
    }
});

document.getElementById('btn-mine-block').addEventListener('click', async (e) => {
    const btn = e.currentTarget;
    const originalText = btn.innerHTML;
    btn.innerHTML = '<span>⛏️ Mining... (Running PoW)</span>';
    btn.disabled = true;
    
    try {
        const hashes = await rpcCall('generatetoaddress', [1]); // Mine 1 block
        console.log("Mined block:", hashes[0]);
        refreshWallet();
        
        showResult('new-address-result', `Mined Block: ${hashes[0]}<br>Reward: 50 BXC`, true);
    } catch (e) {
        console.error("Failed to mine block", e);
        showResult('new-address-result', `Mining failed: ${e.message}`, false);
    } finally {
        btn.innerHTML = originalText;
        btn.disabled = false;
    }
});

document.getElementById('send-form').addEventListener('submit', async (e) => {
    e.preventDefault();
    const address = document.getElementById('send-address').value;
    const amount = parseInt(document.getElementById('send-amount').value, 10);

    try {
        // Disable button
        const btn = e.target.querySelector('button');
        btn.disabled = true;
        btn.textContent = 'Sending...';

        const txHash = await rpcCall('sendtoaddress', [address, amount]);
        showResult('send-result', `Success! TX Hash: ${txHash}`, true);
        
        // Clear form
        e.target.reset();
        refreshWallet();
    } catch (e) {
        showResult('send-result', `Error: ${e.message}`, false);
    } finally {
        const btn = e.target.querySelector('button');
        btn.disabled = false;
        btn.textContent = 'Send Transaction';
    }
});

// --- Explorer / Peers Logic ---
async function refreshPeers() {
    try {
        const peers = await rpcCall('getpeerinfo');
        const tbody = document.getElementById('peers-table-body');
        
        if (peers.length === 0) {
            tbody.innerHTML = '<tr><td colspan="2" style="text-align: center; color: var(--text-muted)">No peers connected</td></tr>';
            return;
        }

        tbody.innerHTML = peers.map(p => `
            <tr>
                <td>${p.id}</td>
                <td>${p.address}</td>
            </tr>
        `).join('');
    } catch (e) {
        console.error("Failed to fetch peers");
    }
}

// Initial Data Load
refreshDashboard();
refreshWallet();
refreshPeers();

// Periodic polling
setInterval(() => {
    // Only poll the active tab
    const activeTab = document.querySelector('.nav-btn.active').getAttribute('data-tab');
    if (activeTab === 'dashboard') refreshDashboard();
    if (activeTab === 'wallet') refreshWallet();
    if (activeTab === 'explorer') refreshPeers();
}, 5000);
