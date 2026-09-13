import asyncio
import json
import urllib.request
import urllib.error
import time
import struct
import hashlib

NODE_RPC_URL = "http://127.0.0.1:8332/"
LISTEN_HOST = "0.0.0.0"
LISTEN_PORT = 3333
DEFAULT_REWARD_ADDRESS = "CAa9pJzmwjELgNxumFkEStnqmedRrnw7Rf"

def compact_size(value):
    if value < 253:
        return struct.pack("<B", value)
    elif value <= 0xFFFF:
        return struct.pack("<B", 0xFD) + struct.pack("<H", value)
    elif value <= 0xFFFFFFFF:
        return struct.pack("<B", 0xFE) + struct.pack("<I", value)
    else:
        return struct.pack("<B", 0xFF) + struct.pack("<Q", value)

class StratumServer:
    def __init__(self):
        self.clients = set()
        self.current_job = None
        self.job_id_counter = 0
        self.jobs = {} # job_id -> job_data

    async def rpc_call(self, method, params=[]):
        payload = {
            "jsonrpc": "2.0",
            "id": 1,
            "method": method,
            "params": params
        }
        data = json.dumps(payload).encode("utf-8")
        req = urllib.request.Request(NODE_RPC_URL, data=data, headers={"Content-Type": "application/json"})
        
        loop = asyncio.get_running_loop()
        try:
            # Run blocking URL request in an executor
            response = await loop.run_in_executor(None, urllib.request.urlopen, req)
            res = json.loads(response.read().decode())
            if res.get("error"):
                print(f"[RPC Error] {res['error']}")
                return None
            return res.get("result")
        except Exception as e:
            print(f"[RPC Exception] {e}")
            return None

    async def poll_node(self):
        print(f"Polling node for mining work every 5 seconds...")
        while True:
            work = await self.rpc_call("getminingwork", [DEFAULT_REWARD_ADDRESS])
            if work:
                # Check if work has changed (e.g. new prev_hash or merkle_root)
                is_new_work = False
                if not self.current_job:
                    is_new_work = True
                else:
                    if self.current_job["prev_hash"] != work["prev_hash"] or self.current_job["merkle_root"] != work["merkle_root"]:
                        is_new_work = True

                if is_new_work:
                    self.job_id_counter += 1
                    job_id = str(self.job_id_counter)
                    self.current_job = work
                    self.current_job["job_id"] = job_id
                    self.jobs[job_id] = self.current_job
                    
                    # keep only last 10 jobs in memory
                    if len(self.jobs) > 10:
                        oldest = min(int(k) for k in self.jobs.keys())
                        del self.jobs[str(oldest)]

                    print(f"[Stratum] New job {job_id}. Broadcasting to {len(self.clients)} miners.")
                    await self.broadcast_notify(job_id, True)

            await asyncio.sleep(5)

    async def broadcast_notify(self, job_id, clean_jobs):
        if not self.clients or not self.current_job:
            return
            
        job = self.current_job
        notify_msg = {
            "id": None,
            "method": "mining.notify",
            "params": [
                job["job_id"],
                job["version"],
                job["prev_hash"],
                job["merkle_root"],
                job["timestamp"],
                job["difficulty_target"],
                job["transactions"],
                clean_jobs
            ]
        }
        
        msg_bytes = (json.dumps(notify_msg) + "\n").encode()
        disconnected = set()
        for writer in self.clients:
            try:
                writer.write(msg_bytes)
                await writer.drain()
            except Exception:
                disconnected.add(writer)
                
        for writer in disconnected:
            self.clients.remove(writer)

    async def handle_client(self, reader, writer):
        addr = writer.get_extra_info('peername')
        print(f"[Stratum] Miner connected: {addr}")
        self.clients.add(writer)
        
        try:
            while True:
                data = await reader.readline()
                if not data:
                    break
                    
                line = data.decode().strip()
                if not line:
                    continue
                    
                try:
                    req = json.loads(line)
                    await self.handle_request(req, writer)
                except json.JSONDecodeError:
                    print(f"[Stratum] Invalid JSON from {addr}")
                    break
        except ConnectionResetError:
            pass
        finally:
            print(f"[Stratum] Miner disconnected: {addr}")
            self.clients.discard(writer)
            writer.close()

    async def handle_request(self, req, writer):
        method = req.get("method")
        msg_id = req.get("id")
        params = req.get("params", [])

        if method == "mining.subscribe":
            # Response: [[ ["mining.notify", "subscription-id"] ], extranonce1, extranonce2_size]
            res = {
                "id": msg_id,
                "result": [ [ ["mining.notify", "ae6812eb4cd7735a302a8a9dd95cf71f"] ], "00000000", 4],
                "error": None
            }
            writer.write((json.dumps(res) + "\n").encode())
            await writer.drain()
            
        elif method == "mining.authorize":
            res = {
                "id": msg_id,
                "result": True,
                "error": None
            }
            writer.write((json.dumps(res) + "\n").encode())
            await writer.drain()
            
            # Immediately send the current job if available
            if self.current_job:
                job = self.current_job
                notify_msg = {
                    "id": None,
                    "method": "mining.notify",
                    "params": [
                        job["job_id"],
                        job["version"],
                        job["prev_hash"],
                        job["merkle_root"],
                        job["timestamp"],
                        job["difficulty_target"],
                        job["transactions"],
                        True
                    ]
                }
                writer.write((json.dumps(notify_msg) + "\n").encode())
                await writer.drain()

        elif method == "mining.submit":
            # params: [worker_name, job_id, nonce_int, timestamp_int]
            if len(params) < 4:
                return
                
            worker, job_id, nonce, timestamp = params[0], str(params[1]), params[2], params[3]
            
            if job_id not in self.jobs:
                res = {"id": msg_id, "result": False, "error": [21, "Job not found", None]}
                writer.write((json.dumps(res) + "\n").encode())
                await writer.drain()
                return
                
            job = self.jobs[job_id]
            
            # Reconstruct the header and block
            header = struct.pack("<I", job["version"])
            header += bytes.fromhex(job["prev_hash"])
            header += bytes.fromhex(job["merkle_root"])
            header += struct.pack("<Q", timestamp)
            header += struct.pack("<I", job["difficulty_target"])
            header += struct.pack("<Q", nonce)
            
            h1 = hashlib.sha256(header).digest()
            h2 = hashlib.sha256(h1).digest()
            
            # We don't verify difficulty here thoroughly, we just forward to the node to let it verify
            # Construct full block
            transactions = job["transactions"]
            full_block = header
            full_block += compact_size(len(transactions))
            for tx_hex in transactions:
                full_block += bytes.fromhex(tx_hex)
                
            block_hex = full_block.hex()
            
            print(f"[Stratum] Submitting block from {worker} (job {job_id}, nonce {nonce})")
            result = await self.rpc_call("submitblock", [block_hex])
            
            if result:
                print(f"[Stratum] Block ACCEPTED: {result}")
                res = {"id": msg_id, "result": True, "error": None}
            else:
                print(f"[Stratum] Block REJECTED")
                res = {"id": msg_id, "result": False, "error": [20, "Block rejected by node", None]}
                
            writer.write((json.dumps(res) + "\n").encode())
            await writer.drain()

async def main():
    server = StratumServer()
    asyncio.create_task(server.poll_node())
    
    tcp_server = await asyncio.start_server(server.handle_client, LISTEN_HOST, LISTEN_PORT)
    addr = tcp_server.sockets[0].getsockname()
    print(f"Stratum proxy listening on {addr}")
    
    async with tcp_server:
        await tcp_server.serve_forever()

if __name__ == "__main__":
    try:
        asyncio.run(main())
    except KeyboardInterrupt:
        print("Stratum proxy stopped.")
