# Blunder in a browser

The whole app, compiled to WebAssembly. Every screen opens and can be pressed. It hears the guitar, plays, and keeps your progress,
songs and recordings.

    brew install llvm lld glslang spirv-cross
    sh web/build.sh              # builds build/web
    python3 web/serve.py         # http://localhost:8123, on this computer only
    node web/wires.mjs           # checks that the page answers everything the app asks for
    sh web/compare.sh            # judges your saved strums on the Mac and in a browser, and lists what differs

`http://localhost:8123/#learn:Em` opens a place by the name `--open` takes. In the console, `await blunder.run(3000)` turns
the loop for three seconds and says how many milliseconds a turn takes, and `blunder.hour = 1` holds the light at night.

## Online

`sh web/deploy.sh` builds it here and puts it on Railway, in the service `web` of the project whose id is in `web/host/project` (that file is
not in Git; needs the `railway` command, signed in). It is a static site: Railway hands out the files from its edge, without
a server, and [doesn't charge for that](https://docs.railway.com/websites). Anyone with the address can open it, and search engines are
asked not to list it. Progress stays in each visitor's browser.

## How it works

Nothing in the app knows about the browser. On the Mac, Blunder asks a window (Blood's `ui.WindowHost`) and `native/` for what
it needs. Here the page answers the same questions.

- `web.blood`: opens the app and turns its loop, as `main.blood` does.
- `files.blood`: files, the clock and other programs, asked of the page.
- `js/host.js`: the window: events, fonts, frames.
- `fonts/`: two free handwriting fonts for computers without Apple's. `index.html` makes them as wide and as high.
- `js/render.js`: draws the frames with WebGPU, or Canvas 2D where there is none. From Blood, with changes listed at its top.
- `js/neck.js`: the room, the guitar and the hand. Nothing about them is written twice:
  - `hand/hand.c` compiles the Mac's own code to `hand.wasm`: the camera, the strings, the finger marks and the hand
    (`native/neck_view.h` and what it includes).
  - `tools/export-models.m` writes the guitar, the ukulele, the sleeve and the pick as GLB files, and the paints and poses.
  - Three.js loads them and writes down which surface is where, as SceneKit does on the Mac.
  - `shader.py` turns `native/scene.metal` into the browser's language. It stops with the line when it meets something it
    doesn't know. Put that in `SPECIAL`.
  - `js/hands.bin` is how the Mac holds every chord. After changing the solver or a chord, run `sh web/hand/build.sh bake`,
    and `sh web/hand/build.sh compare` to check that both hold them the same.
- `js/files.js`: the player's files. The app has them in memory, and what changes is written to the browser's storage
  (IndexedDB) right after, all of it or nothing. The sound of a recording is only in memory while it is needed: `here` in
  `web.blood` holds back a message that plays one until its sound has arrived.
- `js/sound.js` and `js/sound-worklet.js`: the microphone and the speaker, for `native/audio_mac.m`. The browser is told not
  to clean up what it hears. The microphone is closed in the menus and while the page is out of sight.
- `js/listen.js`, `js/network.js` and `js/network-worker.js`: the note network, for `native/listen_mac.m`. It runs beside the
  page, on the graphics chip. The guitar checks want an answer at once, so they use a slower copy in the page.
- `js/mac.js`: stands in for the rest of `native/`.
- `judge.blood` and `compare/`: judge saved strums with the same code as `--judgements`.
- `link.py`: corrects one symbol that Blood 0.0.25 gets wrong for WebAssembly.

## What is missing

- **The Mac's files.** The browser has its own progress, and each browser and address has its own too. Clearing the site's
  data removes it, and a browser that is short of room may do so by itself. Safari does after a week without a visit.
- **Screen readers.** The Mac's window tells them what is on the screen; the page doesn't yet.
- **Firefox** may refuse a microphone that doesn't run at 48 kHz.
