#!/usr/bin/env python3
"""Serves build/web on this computer only: python3 web/serve.py [port]"""
import functools, http.server, pathlib, sys
class Fresh(http.server.SimpleHTTPRequestHandler):
    extensions_map = {**http.server.SimpleHTTPRequestHandler.extensions_map, '.wasm': 'application/wasm', '.js': 'text/javascript', '.wgsl': 'text/plain'}
    def end_headers(self): self.send_header('Cache-Control', 'no-store'); super().end_headers()
    def log_message(self, *_): pass
root = pathlib.Path(__file__).resolve().parent.parent / 'build' / 'web'
port = int(sys.argv[1]) if len(sys.argv) > 1 else 8123
print(f'http://localhost:{port}', flush=True)
http.server.ThreadingHTTPServer(('127.0.0.1', port), functools.partial(Fresh, directory=root)).serve_forever()
