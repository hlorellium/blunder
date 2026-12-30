# What Blunder is built on

Thank you to the people who made these. `make-app.sh` copies this page and the license texts into the app.

## Basic Pitch, by Spotify

`models/nmp.mlpackage` is Spotify's note transcription network. It is how Blunder's neural engine hears notes. The model
is included unchanged.

- Copyright 2022 Spotify AB, [Apache License 2.0](models/LICENSE.txt), with its [NOTICE](models/NOTICE.txt)
- Source: <https://github.com/spotify/basic-pitch>, at commit `fa5997af0a8210982619003269994a1be25eddf3`
- Paper: Bittner et al., "A Lightweight Instrument-Agnostic Model for Polyphonic Note Transcription and Multipitch
  Estimation", ICASSP 2022

In the browser, `web/vendor/basic-pitch.json` and `basic-pitch.bin` are the same network from Spotify's npm package
`@spotify/basic-pitch` 1.0.1, unchanged.

Blunder is not affiliated with or endorsed by Spotify.

## TensorFlow.js, by Google

`web/vendor/tf.js` runs that network in the browser. It is `dist/tf.fesm.min.js` from the npm package `@tensorflow/tfjs`
3.21.0, unchanged.

- Copyright 2022 Google LLC, [Apache License 2.0](web/vendor/LICENSE.txt)
- Source: <https://github.com/tensorflow/tfjs>

## Three.js

`web/vendor/three.js` draws the guitar and the hand in the browser. It is the parts of the npm package `three` 0.188.0 that
`web/js/neck.js` imports, with its GLTFLoader, bundled into one file with esbuild and otherwise unchanged.

- Copyright 2010-2026 Three.js authors, [MIT License](web/vendor/three-LICENSE.txt)
- Source: <https://github.com/mrdoob/three.js>

## Patrick Hand and Caveat Brush

`web/fonts/PatrickHand.woff2` and `web/fonts/CaveatBrush.woff2` stand in for Apple's Noteworthy and Marker Felt in a browser on
a computer that doesn't have those. They come from Google Fonts, packed as WOFF2 and otherwise unchanged.

- Patrick Hand: Copyright 2010-2012 Patrick Wagesreiter, [SIL Open Font License 1.1](web/fonts/PatrickHand-OFL.txt)
- Caveat Brush: Copyright 2015 Google Inc., [SIL Open Font License 1.1](web/fonts/CaveatBrush-OFL.txt)
- Source: <https://github.com/google/fonts>

## WebXR generic hand, by Amazon

`hand/left.glb` is the starting point for the fretting hand. `hand/bake.py` changes it (smoother, with knuckles, tendons,
nails and creases) and writes `native/hand.bin`.

- Copyright (c) 2019 Amazon, [MIT License](hand/LICENSE.md)

## Blood, by Anomaly

Blunder is written in Blood and uses its standard library and its `audio` and `ui` packages. They are downloaded when you
build, and become part of the app.

- Copyright (c) 2026 Anomaly, [MIT License](licenses/blood.txt)
- Blood's own [third-party notices](licenses/blood-third-party.md) and the [Unicode license](licenses/UNICODE-LICENSE.txt)
- Source: <https://github.com/anomalyco/blood>
- `web/js/render.js`, `web/js/abi.js` and `web/js/ui.wgsl` are copied from its `ui.web` and `ui` packages at v0.0.25.
  `render.js` is changed, as it says at its top

## LRCLIB

**Get missing lyrics** looks up synced lyrics on [LRCLIB](https://lrclib.net). No lyrics from it are included here.

## Songs

The three songs a new player starts with, Drunken Sailor, When the Saints Go Marching In and Ode to Joy, are traditional
or out of copyright. The song ideas in `discovery.blood` list only titles, artists, chords, keys to play in and tempos.
