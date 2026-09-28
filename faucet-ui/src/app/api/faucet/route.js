import { NextResponse } from 'next/server';

export async function POST(req) {
  try {
    const body = await req.json();
    const { address } = body;

    if (!address || typeof address !== 'string') {
      return NextResponse.json({ error: 'Invalid address provided' }, { status: 400 });
    }

    // Faucet sends 10 BXC (10 * 10^8 satoshis)
    const amount = 1000000000;

    // RPC details for local BlockCore testnet node
    // Make sure the node is running with --testnet --daemon and has a wallet with funds
    const rpcHost = process.env.RPC_HOST || '127.0.0.1';
    const rpcPort = process.env.RPC_PORT || 19332;
    const rpcUser = process.env.RPC_USER || 'admin';
    const rpcPass = process.env.RPC_PASSWORD || 'admin';

    const rpcPayload = {
      jsonrpc: '2.0',
      id: 1,
      method: 'sendtoaddress',
      params: [address, amount]
    };

    const authHeader = 'Basic ' + Buffer.from(`${rpcUser}:${rpcPass}`).toString('base64');

    const res = await fetch(`http://${rpcHost}:${rpcPort}/`, {
      method: 'POST',
      headers: {
        'Content-Type': 'application/json',
        'Authorization': authHeader
      },
      body: JSON.stringify(rpcPayload)
    });

    if (!res.ok) {
      const errorText = await res.text();
      return NextResponse.json({ error: `RPC failed: ${res.statusText}`, details: errorText }, { status: res.status });
    }

    const rpcData = await res.json();
    
    if (rpcData.error) {
      return NextResponse.json({ error: rpcData.error.message || 'RPC Error' }, { status: 500 });
    }

    return NextResponse.json({ success: true, txid: rpcData.result });
  } catch (error) {
    console.error('Faucet API error:', error);
    return NextResponse.json({ error: 'Internal server error' }, { status: 500 });
  }
}
