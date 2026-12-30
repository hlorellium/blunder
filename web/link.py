#!/usr/bin/env python3
"""Stands between Blood and wasm-ld (see build.sh). Blood 0.0.25 takes the address of blood_ui_live_relayout_cb as if it were
data, though it is a function. WebAssembly keeps the two apart, and wasm-ld crashes on it. This corrects that one word."""
import os, re, shlex, subprocess, sys, tempfile
NAME = 'blood_ui_live_relayout_cb'
tools = os.environ['BLUNDER_LLVM']
args = sys.argv[1:]
with tempfile.TemporaryDirectory() as tmp:
    objs = []
    for a in args:
        if a.startswith('@'): objs += shlex.split(open(a[1:]).read())
    texts = {}
    for o in objs:
        if NAME.encode() in open(o, 'rb').read():
            texts[o] = subprocess.run([f'{tools}/llvm-dis', o, '-o', '-'], check=True, capture_output=True, text=True).stdout
    head = next((m for t in texts.values() if (m := re.search(rf'^define [^\n]*?(\w+) @{NAME}\(([^\n]*?)\)', t, re.M))), None)
    fixed = {}
    for o, t in texts.items():
        t2 = re.sub(rf'^@{NAME} = external [^\n]*$', lambda _: f'declare {head[1]} @{NAME}(' + ', '.join(p.split()[0] for p in head[2].split(',')) + ')', t, flags=re.M) if head else t
        if t2 == t: continue
        ll, bc = f'{tmp}/{len(fixed)}.ll', f'{tmp}/{len(fixed)}.o'
        open(ll, 'w').write(t2)
        subprocess.run([f'{tools}/opt', '-module-summary', ll, '-o', bc], check=True)
        fixed[o] = bc
    rsp = f'{tmp}/objects.rsp'
    open(rsp, 'w').write('\n'.join(shlex.quote(fixed.get(o, o)) for o in objs))
    sys.exit(subprocess.run([os.environ['BLUNDER_WASM_LD']] + [f'@{rsp}' if a.startswith('@') else a for a in args]).returncode)
