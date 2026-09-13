require('dotenv').config();
const express = require('express');
const cors = require('cors');
const axios = require('axios');

const app = express();
const PORT = process.env.PORT || 3000;
const RPC_URL = process.env.RPC_URL || 'http://127.0.0.1:8332';

app.use(cors());
app.use(express.json());

// Helper function to call the C++ JSON-RPC server
async function callRpc(method, params = []) {
    try {
        const response = await axios.post(RPC_URL, {
            jsonrpc: '2.0',
            id: Date.now(),
            method: method,
            params: params
        }, {
            headers: { 'Content-Type': 'application/json' }
        });
        
        if (response.data.error) {
            throw new Error(response.data.error.message);
        }
        
        return response.data.result;
    } catch (error) {
        if (error.response && error.response.data && error.response.data.error) {
             throw new Error(error.response.data.error.message);
        }
        throw error;
    }
}

// GET /api/info -> getblockchaininfo
app.get('/api/info', async (req, res) => {
    try {
        const result = await callRpc('getblockchaininfo');
        res.json(result);
    } catch (err) {
        res.status(500).json({ error: err.message });
    }
});

// GET /api/mempool -> getmempoolinfo
app.get('/api/mempool', async (req, res) => {
    try {
        const result = await callRpc('getmempoolinfo');
        res.json(result);
    } catch (err) {
        res.status(500).json({ error: err.message });
    }
});

// GET /api/peers -> getpeerinfo
app.get('/api/peers', async (req, res) => {
    try {
        const result = await callRpc('getpeerinfo');
        res.json(result);
    } catch (err) {
        res.status(500).json({ error: err.message });
    }
});

// The following endpoints require getblock and gettransaction to be implemented in the C++ RPC
app.get('/api/block/:hash', async (req, res) => {
    try {
        const result = await callRpc('getblock', [req.params.hash]);
        res.json(result);
    } catch (err) {
        res.status(500).json({ error: err.message });
    }
});

app.get('/api/tx/:hash', async (req, res) => {
    try {
        const result = await callRpc('gettransaction', [req.params.hash]);
        res.json(result);
    } catch (err) {
        res.status(500).json({ error: err.message });
    }
});

app.listen(PORT, () => {
    console.log(`Middleware listening on port ${PORT}`);
    console.log(`Proxying to BlockCore RPC at ${RPC_URL}`);
});
