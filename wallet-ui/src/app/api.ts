/**
 * BlockCore Web Wallet — JSON-RPC Client API
 * 
 * Parameterized endpoint support:
 * 1. Explicit runtime endpoint parameter (optional)
 * 2. Client-side stored custom RPC URL (localStorage 'blockcore_rpc_url')
 * 3. Environment variable `process.env.NEXT_PUBLIC_RPC_URL`
 * 4. Direct local daemon `http://127.0.0.1:8332` in Tauri or Next.js dev (:3000),
 *    or relative proxy path `/rpc` in production reverse-proxy builds (prevents Mixed Content errors)
 */

const isLocalDevOrTauri = (): boolean => {
  if (typeof window === 'undefined') return false;
  const { protocol, hostname, port } = window.location;
  const isTauri =
    protocol === 'tauri:' ||
    hostname === 'tauri.localhost' ||
    '__TAURI_INTERNALS__' in window ||
    '__TAURI__' in window;
  const isNextDev =
    process.env.NODE_ENV === 'development' &&
    (hostname === 'localhost' || hostname === '127.0.0.1') &&
    port === '3000';
  return isTauri || isNextDev;
};

export const getRpcUrl = (): string => {
  if (typeof window !== 'undefined') {
    const customUrl = localStorage.getItem('blockcore_rpc_url');
    if (customUrl && customUrl.trim() !== '') {
      return customUrl.trim();
    }
  }
  if (process.env.NEXT_PUBLIC_RPC_URL) {
    return process.env.NEXT_PUBLIC_RPC_URL;
  }
  return isLocalDevOrTauri() ? 'http://127.0.0.1:8332' : '/rpc';
};

export const setCustomRpcUrl = (url: string): void => {
  if (typeof window !== 'undefined') {
    const trimmed = url.trim();
    if (!trimmed) {
      localStorage.removeItem('blockcore_rpc_url');
    } else {
      localStorage.setItem('blockcore_rpc_url', trimmed);
    }
  }
};

export const rpcCall = async (
  method: string,
  params: unknown[] = [],
  customEndpoint?: string
) => {
  const endpoint = customEndpoint || getRpcUrl();
  const res = await fetch(endpoint, {
    method: 'POST',
    headers: {
      'Content-Type': 'application/json',
    },
    body: JSON.stringify({
      jsonrpc: '2.0',
      id: 1,
      method,
      params,
    }),
  });

  if (!res.ok) {
    throw new Error(`HTTP error ${res.status}: ${res.statusText}`);
  }

  const json = await res.json();
  if (json.error) {
    throw new Error(json.error.message || JSON.stringify(json.error));
  }
  return json.result;
};
