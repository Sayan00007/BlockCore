"use client";

import { useEffect, useState } from 'react';

export default function Home() {
  const [data, setData] = useState({
    info: null,
    mempool: null,
    peers: null
  });
  const [loading, setLoading] = useState(true);

  useEffect(() => {
    const fetchData = async () => {
      try {
        const [infoRes, mempoolRes, peersRes] = await Promise.all([
          fetch('http://127.0.0.1:3000/api/info'),
          fetch('http://127.0.0.1:3000/api/mempool'),
          fetch('http://127.0.0.1:3000/api/peers')
        ]);
        
        const info = await infoRes.json();
        const mempool = await mempoolRes.json();
        const peers = await peersRes.json();

        setData({ info, mempool, peers });
      } catch (error) {
        console.error("Failed to fetch blockchain data", error);
      } finally {
        setLoading(false);
      }
    };

    fetchData();
    // Poll every 5 seconds
    const interval = setInterval(fetchData, 5000);
    return () => clearInterval(interval);
  }, []);

  if (loading) {
    return (
      <main className="container">
        <div className="loader">Connecting to BlockCore Network...</div>
      </main>
    );
  }

  return (
    <main className="container">
      <header className="header">
        <div className="logo">BlockCore Explorer</div>
        <div className="status-badge">
          <div className="status-dot"></div>
          Mainnet Synced
        </div>
      </header>

      <div className="grid">
        <div className="glass-card">
          <div className="card-title">Latest Block Height</div>
          <div className="card-value">{data.info?.blocks || 0}</div>
          <div className="card-title">Best Block Hash</div>
          <div className="hash-text">
            {data.info?.bestblockhash || "Genesis Block"}
          </div>
        </div>

        <div className="glass-card">
          <div className="card-title">Mempool Size</div>
          <div className="card-value">{data.mempool?.size || 0} <span style={{fontSize: '1rem', color: 'var(--text-muted)'}}>TXs</span></div>
          <p style={{color: 'var(--text-muted)'}}>Transactions waiting to be mined.</p>
        </div>

        <div className="glass-card">
          <div className="card-title">Connected Peers</div>
          <div className="card-value">{data.peers?.length || 0}</div>
          <div style={{display: 'flex', flexDirection: 'column', gap: '0.5rem'}}>
             {data.peers?.map(peer => (
               <div key={peer.id} className="hash-text" style={{fontSize: '0.75rem'}}>
                 Node {peer.id.substring(0,8)}... @ {peer.address}
               </div>
             ))}
          </div>
        </div>
      </div>
    </main>
  );
}
