"use client";

import { useState, useEffect, useRef } from "react";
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
  const [addressType, setAddressType] = useState<"legacy" | "pqc">("legacy");
  const [copied, setCopied] = useState(false);
  const [isMining, setIsMining] = useState(false);

  // Form states
  const [sendAddress, setSendAddress] = useState("");
  const [sendAmount, setSendAmount] = useState("");

  const receiveAddressRef = useRef("");
  const pendingAddressRef = useRef<Promise<string> | null>(null);

  const fetchData = async () => {
    try {
      const info = await rpcCall("getblockchaininfo");
      setSyncStatus(`Synced at Block #${info.blocks}`);

      const balStr = await rpcCall("getbalance");
      const nodeBalance = Number(String(balStr).replace(/,/g, '')) / 1e8;

      // Get receive address if empty (deduplicated across React StrictMode / overlapping polls)
      let currentAddress = receiveAddressRef.current || receiveAddress;
      if (!currentAddress) {
        try {
          if (!pendingAddressRef.current) {
            pendingAddressRef.current = rpcCall("getnewaddress", ["legacy"]).then((addr) => {
              receiveAddressRef.current = addr;
              setReceiveAddress(addr);
              return addr;
            }).finally(() => {
              pendingAddressRef.current = null;
            });
          }
          currentAddress = await pendingAddressRef.current;
        } catch (e) {
          console.log("Failed to get address", e);
        }
      }

      let addressUtxos: UTXO[] = [];
      if (currentAddress) {
        const unspent = await rpcCall("listunspent", [currentAddress]);
        addressUtxos = Array.isArray(unspent) ? (unspent as UTXO[]) : [];
        setUtxos(addressUtxos);
      }

      const utxoBalance = addressUtxos.reduce((sum, u) => sum + (Number(u.amount) || 0), 0) / 1e8;
      setBalance(nodeBalance > 0 || utxoBalance === 0 ? nodeBalance : utxoBalance);

      // We don't have a gettxhistory RPC yet, so keep mock or empty
      setTxHistory([]);
    } catch (err) {
      console.warn("BlockCore RPC unreachable:", err);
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
      const satoshis = Math.round(parseFloat(sendAmount) * 1e8);
      const txid = await rpcCall("sendtoaddress", [sendAddress, satoshis]);
      alert(`Transaction sent!\nTXID: ${txid}`);
      setSendAddress("");
      setSendAmount("");
      fetchData();
    } catch (err: unknown) {
      alert(`Error sending transaction: ${(err as Error).message}`);
      fetchData();
    }
  };

  const copyToClipboard = async (text: string) => {
    if (!text) return;
    try {
      if (navigator?.clipboard?.writeText) {
        await navigator.clipboard.writeText(text);
        setCopied(true);
        setTimeout(() => setCopied(false), 2000);
        return;
      }
    } catch {
      // Fallback
    }
    const textArea = document.createElement("textarea");
    textArea.value = text;
    textArea.style.position = "fixed";
    textArea.style.left = "-999999px";
    document.body.appendChild(textArea);
    textArea.focus();
    textArea.select();
    try {
      document.execCommand('copy');
      setCopied(true);
      setTimeout(() => setCopied(false), 2000);
    } catch {
      alert("Please copy manually: " + text);
    } finally {
      document.body.removeChild(textArea);
    }
  };

  const generateNewAddress = async (type: "legacy" | "pqc" = "legacy") => {
    try {
      const addr = await rpcCall("getnewaddress", [type]);
      receiveAddressRef.current = addr;
      setReceiveAddress(addr);
      setAddressType(type);
    } catch (e: unknown) {
      alert("Failed to generate address: " + (e as Error).message);
    }
  };

  const handleMineBlock = async () => {
    if (!receiveAddress) {
      alert("No receive address available");
      return;
    }
    setIsMining(true);
    try {
      const info = await rpcCall("generatetoaddress", [1, receiveAddress]);
      alert(`Successfully mined block!\nBlock Hash: ${info[0]}\nReward: 1 BXC credited to this address.`);
      await fetchData();
    } catch (e: unknown) {
      alert("Mining failed: " + (e as Error).message);
    } finally {
      setIsMining(false);
    }
  };

  return (
    <div className="app-container">
      <aside className="sidebar">
        <div className="brand">
          <svg width="24" height="24" viewBox="0 0 24 24" fill="none" xmlns="http://www.w3.org/2000/svg">
            <path d="M12 2L2 7l10 5 10-5-10-5zM2 17l10 5 10-5M2 12l10 5 10-5" stroke="currentColor" strokeWidth="2" strokeLinecap="round" strokeLinejoin="round" />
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
                  <div style={{ marginTop: "24px", display: "flex", gap: "12px", position: "relative", zIndex: 2 }}>
                    <button className="btn-primary" onClick={() => setActiveTab('send')}>Send</button>
                    <button className="btn-secondary" onClick={() => setActiveTab('receive')}>Receive</button>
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
                  <div className="glass-panel" style={{ padding: "32px", maxWidth: "620px" }}>
                    <h2 style={{ fontSize: "20px", marginBottom: "8px" }}>Receive BXC</h2>
                    <p style={{ color: "var(--text-secondary)", marginBottom: "24px", fontSize: "14px" }}>
                      Share this address to receive funds on the BlockCore network.
                    </p>

                    <div style={{ display: "flex", gap: "8px", marginBottom: "16px" }}>
                      <button
                        type="button"
                        className="btn-secondary"
                        style={{
                          flex: 1,
                          background: addressType === 'legacy' ? "var(--accent-color)" : "rgba(255,255,255,0.05)",
                          borderColor: addressType === 'legacy' ? "var(--accent-color)" : "rgba(255,255,255,0.1)"
                        }}
                        onClick={() => generateNewAddress('legacy')}
                      >
                        Standard (Secp256k1)
                      </button>
                      <button
                        type="button"
                        className="btn-secondary"
                        style={{
                          flex: 1,
                          background: addressType === 'pqc' ? "var(--accent-color)" : "rgba(255,255,255,0.05)",
                          borderColor: addressType === 'pqc' ? "var(--accent-color)" : "rgba(255,255,255,0.1)"
                        }}
                        onClick={() => generateNewAddress('pqc')}
                      >
                        Quantum-Secure (PQC)
                      </button>
                    </div>

                    <div style={{
                      background: "rgba(0,0,0,0.4)",
                      padding: "20px",
                      borderRadius: "12px",
                      border: "1px solid rgba(255,255,255,0.08)",
                      marginBottom: "20px",
                      textAlign: "center"
                    }}>
                      <span style={{
                        display: "inline-block",
                        fontSize: "11px",
                        letterSpacing: "1px",
                        textTransform: "uppercase",
                        color: "var(--text-secondary)",
                        marginBottom: "8px"
                      }}>
                        {addressType === 'pqc' ? 'Post-Quantum Dilithium Address' : 'Standard Address'}
                      </span>
                      <div style={{
                        fontFamily: "monospace",
                        fontSize: "16px",
                        color: "var(--accent-color)",
                        wordBreak: "break-all",
                        userSelect: "all",
                        lineHeight: "1.5"
                      }}>
                        {receiveAddress || "Generating address..."}
                      </div>
                    </div>

                    <div style={{ display: "flex", gap: "12px", marginBottom: "24px" }}>
                      <button
                        className="btn-primary"
                        style={{ flex: 1 }}
                        onClick={() => copyToClipboard(receiveAddress)}
                      >
                        {copied ? "✓ Copied to Clipboard!" : "Copy Address"}
                      </button>
                      <button
                        className="btn-secondary"
                        style={{ flex: 1 }}
                        onClick={() => generateNewAddress(addressType)}
                      >
                        Generate New
                      </button>
                    </div>

                    <div style={{
                      padding: "16px",
                      borderRadius: "8px",
                      background: "rgba(59, 130, 246, 0.08)",
                      border: "1px dashed rgba(59, 130, 246, 0.3)"
                    }}>
                      <div style={{ fontSize: "14px", fontWeight: 600, marginBottom: "6px" }}>Need test funds?</div>
                      <p style={{ fontSize: "12px", color: "var(--text-secondary)", marginBottom: "12px" }}>
                        Instantly mine a block (1 BXC reward) directly to this receiving address on your local node.
                      </p>
                      <button
                        className="btn-primary"
                        style={{ width: "100%", background: "#10b981", boxShadow: "0 0 15px rgba(16, 185, 129, 0.4)" }}
                        disabled={isMining || !receiveAddress}
                        onClick={handleMineBlock}
                      >
                        {isMining ? "Mining block..." : "⛏ Mine 1 Block to This Address (+1 BXC)"}
                      </button>
                    </div>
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
                            <div key={idx} style={{ padding: "16px", background: "rgba(255,255,255,0.05)", borderRadius: "8px", display: "flex", justifyContent: "space-between", alignItems: "center", gap: "16px" }}>
                              <div style={{ minWidth: 0, flex: 1 }}>
                                <div style={{ fontSize: "14px", color: "var(--text-secondary)", marginBottom: "4px", wordBreak: "break-all" }}>TXID: {u.txid}</div>
                                <div style={{ fontSize: "12px", color: "var(--text-secondary)" }}>VOUT: {u.vout}</div>
                              </div>
                              <div style={{ fontWeight: "bold", whiteSpace: "nowrap", flexShrink: 0 }}>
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
                          } catch (e: unknown) {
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
