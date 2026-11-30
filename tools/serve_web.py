#!/usr/bin/env python3
"""Serves web/ for local play testing: http://localhost:8080 and, for a phone on the same Wi-Fi,
http://<this Mac's LAN address>:8080. Sends no-cache headers, so a rebuilt game is never hidden
behind a cached index.js / index.wasm, and the wasm MIME type browsers require.

Usage: python3 tools/serve_web.py [--port 8080] [--dir web]
"""
import argparse
import functools
import http.server
import socket
from pathlib import Path


class NoCacheHandler(http.server.SimpleHTTPRequestHandler):
    extensions_map = {**http.server.SimpleHTTPRequestHandler.extensions_map, ".wasm": "application/wasm"}

    def end_headers(self):
        self.send_header("Cache-Control", "no-store, must-revalidate")
        super().end_headers()


def lan_address() -> str:
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    try:
        s.connect(("10.255.255.255", 1))  # no packet is sent; picks the outgoing interface
        return s.getsockname()[0]
    except OSError:
        return ""
    finally:
        s.close()


def main():
    root = Path(__file__).resolve().parent.parent
    ap = argparse.ArgumentParser()
    ap.add_argument("--port", type=int, default=8080)
    ap.add_argument("--dir", default=str(root / "web"))
    a = ap.parse_args()
    if not (Path(a.dir) / "index.html").exists():
        raise SystemExit(f"{a.dir}/index.html not found: run tools/build_web.sh first")
    ip = lan_address()
    print(f"computer: http://localhost:{a.port}", flush=True)
    if ip:
        print(f"phone (same Wi-Fi): http://{ip}:{a.port}", flush=True)
    print("Ctrl+C to stop", flush=True)
    handler = functools.partial(NoCacheHandler, directory=a.dir)
    http.server.ThreadingHTTPServer(("0.0.0.0", a.port), handler).serve_forever()


if __name__ == "__main__":
    main()
