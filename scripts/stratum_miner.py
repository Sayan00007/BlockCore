import socket
import json
import time
import struct
import hashlib
import threading

SERVER_HOST = "127.0.0.1"
SERVER_PORT = 3333
WORKER_NAME = "worker1"

current_job = None
job_lock = threading.Lock()
sock = socket.socket(socket.AF_INET, socket.SOCK_STREAM)

def send_msg(method, params=[]):
    global msg_id
    msg = {
        "id": msg_id,
        "method": method,
        "params": params
    }
    msg_id += 1
    sock.sendall((json.dumps(msg) + "\n").encode())

msg_id = 1

def miner_thread():
    global current_job
    print("Miner thread started.")
    
    while True:
        job_lock.acquire()
        job = current_job
        job_lock.release()
        
        if not job:
            time.sleep(1)
            continue
            
        job_id = job["job_id"]
        version = job["version"]
        prev_hash = bytes.fromhex(job["prev_hash"])
        merkle_root = bytes.fromhex(job["merkle_root"])
        timestamp = job["timestamp"]
        difficulty_target = job["difficulty_target"]
        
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
                
        target_bytes = bytes(target)
        nonce = 0
        
        print(f"Mining job {job_id}...")
        while True:
            # Check if job changed
            job_lock.acquire()
            changed = (current_job is None or current_job["job_id"] != job_id)
            job_lock.release()
            
            if changed:
                break
                
            header = struct.pack("<I", version)
            header += prev_hash
            header += merkle_root
            header += struct.pack("<Q", timestamp)
            header += struct.pack("<I", difficulty_target)
            header += struct.pack("<Q", nonce)
            
            h1 = hashlib.sha256(header).digest()
            h2 = hashlib.sha256(h1).digest()
            
            if h2 <= target_bytes:
                print(f"Found block! Job: {job_id}, Nonce: {nonce}, Hash: {h2.hex()}")
                send_msg("mining.submit", [WORKER_NAME, job_id, nonce, timestamp])
                # Sleep a bit to prevent resubmitting the same nonce while waiting for a new job
                time.sleep(2)
                break
                
            nonce += 1
            if nonce % 100000 == 0:
                print(f"Hashing... Nonce: {nonce}")
                
def listen_thread():
    global current_job
    buffer = ""
    while True:
        try:
            data = sock.recv(4096)
            if not data:
                break
            buffer += data.decode()
            
            while "\n" in buffer:
                line, buffer = buffer.split("\n", 1)
                line = line.strip()
                if not line:
                    continue
                    
                msg = json.loads(line)
                method = msg.get("method")
                
                if method == "mining.notify":
                    params = msg.get("params")
                    job_lock.acquire()
                    current_job = {
                        "job_id": params[0],
                        "version": params[1],
                        "prev_hash": params[2],
                        "merkle_root": params[3],
                        "timestamp": params[4],
                        "difficulty_target": params[5]
                    }
                    job_lock.release()
                    print(f"Received new job: {params[0]}")
                    
                elif msg.get("id") is not None:
                    # Result of a request
                    print(f"Response to {msg['id']}: {msg.get('result')}, Error: {msg.get('error')}")
                    
        except Exception as e:
            print(f"Socket error: {e}")
            break

if __name__ == "__main__":
    sock.connect((SERVER_HOST, SERVER_PORT))
    print(f"Connected to Stratum server at {SERVER_HOST}:{SERVER_PORT}")
    
    t1 = threading.Thread(target=listen_thread, daemon=True)
    t1.start()
    
    t2 = threading.Thread(target=miner_thread, daemon=True)
    t2.start()
    
    send_msg("mining.subscribe", ["miner/1.0.0"])
    send_msg("mining.authorize", [WORKER_NAME, "password"])
    
    try:
        while True:
            time.sleep(1)
    except KeyboardInterrupt:
        print("Miner stopped.")
