# Blunder in a browser

The whole app, compiled to WebAssembly. Every screen opens and can be pressed. It can't hear or make a sound yet.

    brew install llvm lld
    sh web/build.sh              # builds build/web
    python3 web/serve.py         # http://localhost:8123, on this computer only
    node web/wires.mjs           # checks that the page answers everything the app asks for

`http://localhost:8123/#learn:Em` opens a place by the name `--open` takes. In the console, `await blunder.run(3000)` turns
the loop for three seconds and says how many milliseconds a turn takes.

## How it works

Nothing in the app knows about the browser. On the Mac, Blunder asks a window (Blood's `ui.WindowHost`) and `native/` for what
it needs. Here the page answers the same questions.

- `web.blood`: opens the app and turns its loop, as `main.blood` does.
- `files.blood`: files, the clock and other programs, asked of the page.
- `js/host.js`: the window: events, fonts, frames.
- `js/render.js`: draws the frames with WebGPU, or Canvas 2D where there is none. From Blood, with changes listed at its top.
- `js/room.js`: the painted room and its light, a plain copy of `native/scene.metal`.
- `js/files.js`: the player's files.
- `js/mac.js`: stands in for the rest of `native/`.
- `link.py`: corrects one symbol that Blood 0.0.25 gets wrong for WebAssembly.

## What is missing

- **Microphone, speaker and note network.** `js/mac.js` says there is no microphone, so Blunder says so too.
- **The guitar and the hand**, the chalk's grain, the curtains, the leaves, the outlines round what can be pressed, and the
  camera's way between places (they fade).
- **Saving.** Files last until the page is reloaded.
- **Screen readers.** The Mac's window tells them what is on the screen; the page doesn't yet.
- Some words still speak of "this Mac".
