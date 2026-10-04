"use client";

import { useState, useEffect } from "react";

interface Tx {
  hash: string;
  date: string;
  amount: number;
  type: string;
}

export default function Home() {
  const [activeTab, setActiveTab] = useState("dashboard");
  const [balance, setBalance] = useState<number>(0);
  const [txHistory, setTxHistory] = useState<Tx[]>([]);
  const [syncStatus, setSyncStatus] = useState("Checking...");

  // Form states
  const [sendAddress, setSendAddress] = useState("");
  const [sendAmount, setSendAmount] = useState("");

  const fetchBalance = async () => {
    try {
      await new Promise(resolve => setTimeout(resolve, 100));
      // Mocked for UI, actual node needs getbalance API
      setBalance(150.45);
      setSyncStatus("Synced at Block #10,432");
      setTxHistory([
        { hash: "0x8fae...39bd", date: "2026-09-14", amount: 12.5, type: "receive" },
        { hash: "0x12dc...88fa", date: "2026-09-13", amount: -1.0, type: "send" },
      ]);
    } catch (err) {
      console.error(err);
      setSyncStatus("Offline");
    }
  };

  useEffect(() => {
    // eslint-disable-next-line react-hooks/set-state-in-effect
    fetchBalance();
  }, []);

  const handleSend = (e: React.FormEvent) => {
    e.preventDefault();
    alert(`Sending ${sendAmount} BXC to ${sendAddress}`);
    setSendAddress("");
    setSendAmount("");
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
            <div style={{ background: "rgba(0,0,0,0.3)", padding: "16px", borderRadius: "8px", fontFamily: "monospace", fontSize: "18px", color: "var(--accent-color)" }}>
              bxc1qmockaddress99948274hfae
            </div>
            <button className="btn-primary" style={{ marginTop: "24px" }} onClick={() => alert('Address copied!')}>Copy Address</button>
          </div>
        )}

        {activeTab === 'coincontrol' && (
          <div className="glass-panel" style={{ padding: "32px" }}>
            <p style={{ color: "var(--text-secondary)" }}>UTXO selection and manual coin control will be available here.</p>
          </div>
        )}

      </main>
    </div>
  );
}
