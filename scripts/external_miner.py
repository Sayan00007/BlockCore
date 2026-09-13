import json
import urllib.request
import urllib.error
import hashlib
import struct
import time
import binascii

# BlockCore RPC Settings
RPC_URL = "http://localhost:8332/"
REWARD_ADDRESS = "CAa9pJzmwjELgNxumFkEStnqmedRrnw7Rf"

def rpc_call(method, params=[]):
    payload = {
        "jsonrpc": "2.0",
        "id": 1,
        "method": method,
        "params": params
    }
    data = json.dumps(payload).encode("utf-8")
    req = urllib.request.Request(RPC_URL, data=data, headers={"Content-Type": "application/json"})
    try:
        with urllib.request.urlopen(req) as response:
            res = json.loads(response.read().decode())
            if res.get("error"):
                raise Exception(f"RPC Error: {res['error']}")
            return res.get("result")
    except urllib.error.URLError as e:
        raise Exception(f"Connection failed: {e}")

def compact_size(value):
    if value < 253:
        return struct.pack("<B", value)
    elif value <= 0xFFFF:
        return struct.pack("<B", 0xFD) + struct.pack("<H", value)
    elif value <= 0xFFFFFFFF:
        return struct.pack("<B", 0xFE) + struct.pack("<I", value)
    else:
        return struct.pack("<B", 0xFF) + struct.pack("<Q", value)

def mine_block():
    print(f"Fetching mining work for address: {REWARD_ADDRESS}")
    work = rpc_call("getminingwork", [REWARD_ADDRESS])
    
    version = work["version"]
    prev_hash = bytes.fromhex(work["prev_hash"])
    merkle_root = bytes.fromhex(work["merkle_root"])
    timestamp = work["timestamp"]
    difficulty_target = work["difficulty_target"]
    transactions = work["transactions"]

    print(f"Mining block... Target Diff: {difficulty_target}, Txs: {len(transactions)}")

    # We iterate over the nonce to find a valid block hash
    nonce = 0
    start_time = time.time()
    
    while nonce < 0xFFFFFFFF:
        # Construct the 88-byte header
        # version (4) + prev_hash (32) + merkle_root (32) + timestamp (8) + diff (4) + nonce (8)
        # Assuming little endian for ints (as typical for blockchains)
        header = struct.pack("<I", version)
        header += prev_hash
        header += merkle_root
        header += struct.pack("<Q", timestamp)
        header += struct.pack("<I", difficulty_target)
        header += struct.pack("<Q", nonce)
        
        # Double SHA-256
        h1 = hashlib.sha256(header).digest()
        h2 = hashlib.sha256(h1).digest()
        
        # Difficulty represents the compact representation (nBits).
        # We calculate the target hash directly.
        exponent = (difficulty_target >> 24) & 0xFF
        mantissa = difficulty_target & 0x007FFFFF
        
        target = bytearray(32)
        if exponent <= 3:
            mantissa >>= (8 * (3 - exponent))
            target[31] = (mantissa >> 0) & 0xFF
        else:
            pos = exponent - 3
            if pos + 2 < 32:
                idx = 32 - pos - 3
                target[idx] = (mantissa >> 16) & 0xFF
                target[idx + 1] = (mantissa >> 8) & 0xFF
                target[idx + 2] = (mantissa >> 0) & 0xFF
                
        # To compare, we reverse h2 because our hash representation uses MSB at index 0.
        # Actually in C++ `hash[0]` is MSB. `h2` is the standard sha256 output (where index 0 is MSB).
        # We can just compare h2 as bytes directly to target if both are big-endian.
        # Note: Bitcoin traditionally reverses the hash, but let's see how our BlockCore does it.
        # BlockCore `meetsDifficulty` compares `hash` and `expanded` byte-by-byte from index 0.
        # So we can just compare `h2` directly with `target` lexicographically.
        
        # Wait, bytes comparison in python is lexicographical!
        if h2 <= bytes(target):
            elapsed = time.time() - start_time
            print(f"Found block! Nonce: {nonce}, Hash: {h2.hex()}, Time: {elapsed:.2f}s")
            
            # Construct the full serialized block
            # Full block = Header + TxCount (CompactSize) + All Txs
            full_block = header
            full_block += compact_size(len(transactions))
            for tx_hex in transactions:
                full_block += bytes.fromhex(tx_hex)
                
            block_hex = full_block.hex()
            
            # Submit the block
            print("Submitting block...")
            try:
                res = rpc_call("submitblock", [block_hex])
                print(f"Block accepted! Hash: {res}")
                return True
            except Exception as e:
                print(f"Failed to submit block: {e}")
                return False
                
        nonce += 1
        if nonce % 100000 == 0:
            print(f"Hashing... Nonce: {nonce}")

    print("Nonce exhausted without finding a block.")
    return False

if __name__ == "__main__":
    try:
        mine_block()
    except Exception as e:
        print(f"Error: {e}")
