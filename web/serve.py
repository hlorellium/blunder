#!/usr/bin/env python3
"""Serves build/web on this computer only: python3 web/serve.py [port]

With --strums OUT FILE... it also hands those recordings to web/compare, writes what the browser judged to OUT, and stops.
"""
import functools, http.server, json, pathlib, sys, threading, urllib.parse

here = pathlib.Path(__file__).resolve().parent
root = here.parent / 'build' / 'web'
args = sys.argv[1:]
strums, out = {}, None
if '--strums' in args:
    at = args.index('--strums')
    out = pathlib.Path(args[at + 1])
    for f in map(pathlib.Path, args[at + 2:]):
        strums[f.name] = f
    args = args[:at]
port = int(args[0]) if args else 8123


def groups():
    """Each recording to judge, with the files that belong to it."""
    for name, f in strums.items():
        files = {name: f}
        if name.endswith('.json'):
            for g in (f.with_suffix('.wav'), f.with_name(f.stem + '_strum.wav')):
                if g.exists():
                    files[g.name] = g
        yield name, files


class Fresh(http.server.SimpleHTTPRequestHandler):
    extensions_map = {**http.server.SimpleHTTPRequestHandler.extensions_map, '.wasm': 'application/wasm', '.js': 'text/javascript', '.wgsl': 'text/plain', '.webp': 'image/webp'}

    def end_headers(self):
        self.send_header('Cache-Control', 'no-store')
        super().end_headers()

    def log_message(self, *_):
        pass

    def reply(self, body, kind='application/octet-stream'):
        self.send_response(200)
        self.send_header('Content-Type', kind)
        self.send_header('Content-Length', str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def ours(self):
        """Another site must not reach the recordings by giving this computer a name of its own."""
        return self.headers.get('Host') in (f'localhost:{port}', f'127.0.0.1:{port}')

    def do_GET(self):
        path = urllib.parse.unquote(self.path.split('?')[0])
        if out and path.startswith('/strums/'):
            if not self.ours():
                return self.send_error(403)
            if path == '/strums/':
                return self.reply(json.dumps([{'judge': n, 'files': list(fs), 'size': sum(f.stat().st_size for f in fs.values())} for n, fs in groups()]).encode(), 'application/json')
            every = {n: f for _, fs in groups() for n, f in fs.items()}
            f = every.get(path[len('/strums/'):])
            return self.reply(f.read_bytes()) if f else self.send_error(404)
        super().do_GET()

    def translate_path(self, path):
        clean = path.split('?')[0]
        if out and clean.startswith('/compare/'):
            return str(here / 'compare' / (pathlib.PurePosixPath(clean).name if clean != '/compare/' else ''))
        return super().translate_path(path)

    def do_POST(self):
        if not out or self.path != '/judged' or not self.ours() or self.headers.get('Origin') not in (f'http://localhost:{port}', f'http://127.0.0.1:{port}'):
            return self.send_error(403)
        out.write_bytes(self.rfile.read(int(self.headers['Content-Length'])))
        self.reply(b'')
        threading.Thread(target=self.server.shutdown).start()


print(f'http://localhost:{port}' + ('/compare/' if out else ''), flush=True)
http.server.ThreadingHTTPServer(('127.0.0.1', port), functools.partial(Fresh, directory=root)).serve_forever()
