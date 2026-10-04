"use client";

import { useState, useEffect } from "react";
import { rpcCall } from "./api";

interface Tx {
  hash: string;
  date: string;
  amount: number;
  type: string;
}

interface UTXO {
  txid: string;
  vout: number;
  amount: number;
  confirmations: number;
}

export default function Home() {
  const [activeTab, setActiveTab] = useState("dashboard");
  const [balance, setBalance] = useState<number>(0);
  const [txHistory, setTxHistory] = useState<Tx[]>([]);
  const [utxos, setUtxos] = useState<UTXO[]>([]);
  const [syncStatus, setSyncStatus] = useState("Checking...");
  const [receiveAddress, setReceiveAddress] = useState("");

  // Form states
  const [sendAddress, setSendAddress] = useState("");
  const [sendAmount, setSendAmount] = useState("");

  const fetchData = async () => {
    try {
      const info = await rpcCall("getblockchaininfo");
      setSyncStatus(`Synced at Block #${info.blocks}`);
      
      const balStr = await rpcCall("getbalance");
      setBalance(Number(balStr.replace(/,/g, '')) / 1e8); // satoshis to BXC? Or maybe it's returned as string

      // Get receive address if empty
      let currentAddress = receiveAddress;
      if (!currentAddress) {
         try {
             currentAddress = await rpcCall("getnewaddress", ["legacy"]);
             setReceiveAddress(currentAddress);
         } catch (e) {
             console.log("Failed to get address", e);
         }
      }

      if (currentAddress) {
          const unspent = await rpcCall("listunspent", [[currentAddress]]);
          setUtxos(Array.isArray(unspent) ? (unspent as UTXO[]) : []);
      }

      // We don't have a gettxhistory RPC yet, so keep mock or empty
      setTxHistory([]);
    } catch (err) {
      console.error(err);
      setSyncStatus("Offline");
    }
  };

  useEffect(() => {
    // eslint-disable-next-line react-hooks/set-state-in-effect
    fetchData();
    const interval = setInterval(fetchData, 5000);
    return () => clearInterval(interval);
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [receiveAddress]);

  const handleSend = async (e: React.FormEvent) => {
    e.preventDefault();
    try {
        const satoshis = Math.floor(parseFloat(sendAmount) * 1e8);
        const txid = await rpcCall("sendtoaddress", [sendAddress, satoshis]);
        alert(`Transaction sent!\nTXID: ${txid}`);
        setSendAddress("");
        setSendAmount("");
        fetchData();
    } catch (err: unknown) {
        alert(`Error sending transaction: ${(err as Error).message}`);
    }
  };

  return (
    <div className="app-container">
      <aside className="sidebar">
        <div className="brand">
          <svg width="24" height="24" viewBox="0 0 24 24" fill="none" xmlns="http://www.w3.org/2000/svg">
            <path d="M12 2L2 7l10 5 10-5-10-5zM2 17l10 5 10-5M2 12l10 5 10-5" stroke="currentColor" strokeWidth="2" strokeLinecap="round" strokeLinejoin="round"/>
          </svg>
          BlockCore
        </div>
        <nav>
          <div className={`nav-item ${activeTab === 'dashboard' ? 'active' : ''}`} onClick={() => setActiveTab('dashboard')}>
            Dashboard
          </div>
          <div className={`nav-item ${activeTab === 'send' ? 'active' : ''}`} onClick={() => setActiveTab('send')}>
            Send
          </div>
          <div className={`nav-item ${activeTab === 'receive' ? 'active' : ''}`} onClick={() => setActiveTab('receive')}>
            Receive
          </div>
          <div className={`nav-item ${activeTab === 'coincontrol' ? 'active' : ''}`} onClick={() => setActiveTab('coincontrol')}>
            Coin Control
          </div>
          <div className={`nav-item ${activeTab === 'contracts' ? 'active' : ''}`} onClick={() => setActiveTab('contracts')}>
            Smart Contracts
          </div>
          <div className={`nav-item ${activeTab === 'settings' ? 'active' : ''}`} onClick={() => setActiveTab('settings')}>
            Settings
          </div>
        </nav>
      </aside>

      <main className="main-content">
        <header className="header">
          <h1>{activeTab.charAt(0).toUpperCase() + activeTab.slice(1)}</h1>
          <div style={{ color: "var(--text-secondary)", fontSize: "14px" }}>
            <span style={{ display: "inline-block", width: "8px", height: "8px", borderRadius: "50%", background: syncStatus.includes("Synced") ? "var(--success)" : "var(--danger)", marginRight: "8px" }}></span>
            {syncStatus}
          </div>
        </header>

        {activeTab === 'dashboard' && (
          <>
            <div className="card-row">
              <div className="glass-panel balance-card">
                <div className="balance-title">Available Balance</div>
                <div className="balance-amount">
                  {balance.toFixed(2)} <span>BXC</span>
                </div>
                <div style={{ marginTop: "24px", display: "flex", gap: "12px" }}>
                  <button className="btn-primary" onClick={() => setActiveTab('send')}>Send</button>
                  <button className="btn-primary" style={{ background: "rgba(255,255,255,0.1)", boxShadow: "none" }} onClick={() => setActiveTab('receive')}>Receive</button>
                </div>
              </div>
            </div>

            <div>
              <h2 style={{ fontSize: "18px", marginBottom: "16px", color: "var(--text-secondary)" }}>Recent Transactions</h2>
              <div className="glass-panel" style={{ padding: "8px" }}>
                <div className="tx-list">
                  {txHistory.map((tx, i) => (
                    <div className="tx-item" key={i}>
                      <div className="tx-info">
                        <span className="tx-hash">{tx.hash}</span>
                        <span className="tx-date">{tx.date}</span>
                      </div>
                      <div className={`tx-amount ${tx.amount > 0 ? 'positive' : 'negative'}`}>
                        {tx.amount > 0 ? '+' : ''}{tx.amount} BXC
                      </div>
                    </div>
                  ))}
                </div>
              </div>
            </div>
          </>
        )}

        {activeTab === 'send' && (
          <div className="glass-panel" style={{ padding: "32px", maxWidth: "600px" }}>
            <form onSubmit={handleSend}>
              <div className="form-group">
                <label>Pay To</label>
                <input 
                  type="text" 
                  className="form-control" 
                  placeholder="Enter BlockCore Address" 
                  value={sendAddress}
                  onChange={(e) => setSendAddress(e.target.value)}
                  required 
                />
              </div>
              <div className="form-group">
                <label>Amount (BXC)</label>
                <input 
                  type="number" 
                  step="0.0001"
                  className="form-control" 
                  placeholder="0.00" 
                  value={sendAmount}
                  onChange={(e) => setSendAmount(e.target.value)}
                  required 
                />
              </div>
              <div style={{ marginTop: "32px" }}>
                <button type="submit" className="btn-primary" style={{ width: "100%" }}>Send Transaction</button>
              </div>
            </form>
          </div>
        )}

        {activeTab === 'receive' && (
          <div className="glass-panel" style={{ padding: "32px", maxWidth: "600px", textAlign: "center" }}>
            <p style={{ color: "var(--text-secondary)", marginBottom: "24px" }}>Your Receiving Address:</p>
            <div style={{ background: "rgba(0,0,0,0.3)", padding: "16px", borderRadius: "8px", fontFamily: "monospace", fontSize: "18px", color: "var(--accent-color)", wordBreak: "break-all" }}>
              {receiveAddress || "Generating..."}
            </div>
            <button className="btn-primary" style={{ marginTop: "24px" }} onClick={() => { navigator.clipboard.writeText(receiveAddress); alert('Address copied!'); }}>Copy Address</button>
          </div>
        )}

        {activeTab === 'coincontrol' && (
          <div className="glass-panel" style={{ padding: "32px" }}>
            <h2 style={{ marginBottom: "16px" }}>Coin Control (UTXOs)</h2>
            {utxos.length === 0 ? (
                <p style={{ color: "var(--text-secondary)" }}>No UTXOs found for your address.</p>
            ) : (
                <div style={{ display: "flex", flexDirection: "column", gap: "12px" }}>
                    {utxos.map((u, idx) => (
                        <div key={idx} style={{ padding: "16px", background: "rgba(255,255,255,0.05)", borderRadius: "8px", display: "flex", justifyContent: "space-between" }}>
                            <div>
                                <div style={{ fontSize: "14px", color: "var(--text-secondary)", marginBottom: "4px" }}>TXID: {u.txid}</div>
                                <div style={{ fontSize: "12px", color: "var(--text-secondary)" }}>VOUT: {u.vout}</div>
                            </div>
                            <div style={{ fontWeight: "bold" }}>
                                {(u.amount / 1e8).toFixed(8)} BXC
                            </div>
                        </div>
                    ))}
                </div>
            )}
          </div>
        )}

        {activeTab === 'contracts' && (
          <div className="glass-panel" style={{ padding: "32px" }}>
            <h2 style={{ marginBottom: "16px" }}>EUTXO Smart Contracts</h2>
            <p style={{ color: "var(--text-secondary)", marginBottom: "24px" }}>
              Deploy and interact with WebAssembly (WASM) smart contracts on the BlockCore network.
            </p>
            
            <div style={{ marginBottom: "24px", padding: "16px", background: "rgba(255,255,255,0.05)", borderRadius: "8px" }}>
                <h3 style={{ marginBottom: "12px", fontSize: "16px" }}>Deploy Contract</h3>
                <input type="file" accept=".wasm" className="form-control" style={{ marginBottom: "12px" }} />
                <input type="number" className="form-control" placeholder="Endowment (BXC)" style={{ marginBottom: "12px" }} />
                <button className="btn-primary" onClick={() => alert("WASM deployment requires manual raw transaction construction. Coming soon to RPC!")}>Deploy WASM</button>
            </div>

            <div style={{ padding: "16px", background: "rgba(255,255,255,0.05)", borderRadius: "8px" }}>
                <h3 style={{ marginBottom: "12px", fontSize: "16px" }}>Interact with Contract</h3>
                <input type="text" className="form-control" placeholder="Contract UTXO (txid:vout)" style={{ marginBottom: "12px" }} />
                <input type="text" className="form-control" placeholder="Redeemer (Hex)" style={{ marginBottom: "12px" }} />
                <button className="btn-primary" onClick={() => alert("Interaction requires manual raw transaction construction. Coming soon to RPC!")}>Execute Contract</button>
            </div>
          </div>
        )}

        {activeTab === 'settings' && (
          <div className="glass-panel" style={{ padding: "32px" }}>
            <h2 style={{ marginBottom: "16px" }}>Wallet Settings</h2>
            
            <div style={{ marginBottom: "24px" }}>
                <button className="btn-primary" onClick={async () => {
                    try {
                        const res = await rpcCall("getmnemonic");
                        alert(`Your Mnemonic Phrase:\n\n${res.mnemonic || res}\n\nWARNING: NEVER SHARE THIS WITH ANYONE!`);
                    } catch(e: unknown) {
                        alert("Error: " + (e as Error).message);
                    }
                }}>Backup Wallet</button>
            </div>

            <div style={{ marginBottom: "24px", padding: "16px", background: "rgba(255,255,255,0.05)", borderRadius: "8px" }}>
                <h3 style={{ marginBottom: "12px", fontSize: "16px" }}>Restore Wallet</h3>
                <input id="restore_phrase" type="text" className="form-control" placeholder="Enter 12-word mnemonic phrase" style={{ marginBottom: "12px" }} />
                <button className="btn-primary" onClick={async () => {
                    const phrase = (document.getElementById("restore_phrase") as HTMLInputElement).value;
                    if (!phrase) return;
                    try {
                        await rpcCall("importmnemonic", [phrase]);
                        alert("Wallet restored successfully!");
                        window.location.reload();
                    } catch (e: unknown) {
                        alert("Restore failed: " + (e as Error).message);
                    }
                }}>Restore</button>
            </div>

            <div style={{ padding: "16px", background: "rgba(255,255,255,0.05)", borderRadius: "8px" }}>
                <h3 style={{ marginBottom: "12px", fontSize: "16px" }}>Mining</h3>
                <p style={{ color: "var(--text-secondary)", marginBottom: "12px", fontSize: "14px" }}>Mine blocks directly from the GUI (CPU Mining).</p>
                <button className="btn-primary" style={{ background: "var(--accent-color)", color: "#000" }} onClick={async () => {
                    try {
                        const info = await rpcCall("generatetoaddress", [1, receiveAddress]);
                        alert(`Mined block!\nHash: ${info[0]}`);
                        fetchData();
                    } catch (e: unknown) {
                        alert("Mining failed: " + (e as Error).message);
                    }
                }}>Mine 1 Block</button>
            </div>
          </div>
        )}

      </main>
    </div>
  );
}
