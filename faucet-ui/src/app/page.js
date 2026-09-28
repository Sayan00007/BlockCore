'use client';

import { useState } from 'react';

export default function FaucetPage() {
  const [address, setAddress] = useState('');
  const [loading, setLoading] = useState(false);
  const [result, setResult] = useState(null); // { type: 'success' | 'error', message: string, txid?: string }

  const handleSubmit = async (e) => {
    e.preventDefault();
    if (!address) return;

    setLoading(true);
    setResult(null);

    try {
      const res = await fetch('/api/faucet', {
        method: 'POST',
        headers: { 'Content-Type': 'application/json' },
        body: JSON.stringify({ address })
      });

      const data = await res.json();

      if (res.ok) {
        setResult({
          type: 'success',
          message: 'Funds sent successfully!',
          txid: data.txid
        });
        setAddress('');
      } else {
        setResult({
          type: 'error',
          message: data.error || 'Failed to send funds'
        });
      }
    } catch (err) {
      setResult({
        type: 'error',
        message: 'Network error occurred. Please try again.'
      });
    } finally {
      setLoading(false);
    }
  };

  return (
    <div className="container">
      <div className="glass-panel">
        <div className="header">
          <h1>BlockCore Testnet Faucet</h1>
          <p>Enter your testnet address to receive 10 BXC</p>
        </div>

        <form onSubmit={handleSubmit}>
          <div className="form-group">
            <label htmlFor="address">Wallet Address</label>
            <input
              id="address"
              type="text"
              placeholder="e.g. 1A1zP1eP5QGefi2DMPTfTL5SLmv7DivfNa"
              value={address}
              onChange={(e) => setAddress(e.target.value)}
              disabled={loading}
              required
            />
          </div>

          <button type="submit" className="submit-btn" disabled={loading || !address}>
            {loading ? <span className="loader"></span> : 'Request Funds'}
          </button>
        </form>

        {result && (
          <div className={`message ${result.type}`}>
            <p>{result.message}</p>
            {result.txid && (
              <p style={{ marginTop: '0.5rem', fontSize: '0.85rem' }}>
                TXID: <br />
                <a 
                  href={`http://localhost:3000/tx/${result.txid}`} 
                  target="_blank" 
                  rel="noopener noreferrer"
                  className="tx-link"
                >
                  {result.txid}
                </a>
              </p>
            )}
          </div>
        )}
      </div>
    </div>
  );
}
