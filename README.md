# Blunder

*Play, get it wrong, play it again.*

A guitar teacher for the Mac that listens while you play. Strum a real guitar in front of your Mac, and Blunder hears which
chord it was, which string let it down, and which finger to move.

![The club room, with today's practice on the board](docs/home.jpg)

It all happens in one place: a school music club on a summer afternoon. The board says what to work on today, songs lie on
the table, and the amp is there to jam with.

![Learning Em, one string at a time](docs/learn-Em.jpg)

## What it does

- **Chords**, one string at a time, with a hand that shows where the fingers go. The advice is about your strum: an extra
  low string, a wrong fret, a string that didn't ring.
- **Changes** between two chords, timed in each direction.
- **Songs** from a songbook, at your own pace or with the band. Loop the bars that are hard.
- **Rhythm**, a **tuner**, and a **jam** with a backing band.
- **A small plan for each day** and a diary of what got better. There are no streaks to lose.

Blunder makes mistakes too, especially with a string that is hard to hear. When it isn't sure, a strum costs you nothing.

## Your own music

Blunder brings the teaching, and you bring the songs. Three old ones are included to start with. Others are plain text
files that you drop onto the window:

```
title: My song
bpm: 88
strum: D-D-DUD-

[Verse]
Am | C D | Am | G
```

[Adding your own songs](docs/songs.md) explains the rest, and [song providers](docs/providers.md) connect a catalog of
your own.

## Get it

Download the DMG from [Releases](https://github.com/hlorellium/blunder/releases), open it and drag Blunder onto
Applications. You need a Mac with an Apple silicon chip and macOS 15 or later.

Apple hasn't checked this app, so macOS stops it the first time. Try to open it once, then go to **System Settings →
Privacy & Security** and choose **Open Anyway**. macOS also asks for the microphone, so that Blunder can hear you.

## Build it

You need a Mac with macOS 15 or later, Apple's command line tools (`xcode-select --install`) and
[Blood](https://github.com/anomalyco/blood) 0.0.25:

```sh
curl -fsSL https://blood-lang.org/install.sh | sh
```

Then:

```sh
git clone https://github.com/hlorellium/blunder.git
cd blunder
./make-app.sh
open build/Blunder.app
```

macOS asks for the microphone the first time. Blunder has been built and tried on an Apple silicon Mac only.

To look around without a guitar, let a pretend player do the strumming:

```sh
build/Blunder.app/Contents/MacOS/blunder --pretend
```

Run the tests with `blood test --release`, after the first build. `./make-dmg.sh` packs the app into a DMG.

To make a release, set the version in `native/Info.plist`, then push a tag with the same number, such as `v0.1.0`. GitHub
runs the tests and drafts a release with the DMG.

## Privacy

The listening happens on your Mac, and the sound never leaves it. Recordings and progress are kept in
`~/Library/Application Support/Blunder`. Blunder goes online only when you choose **Get missing lyrics**, which sends song
titles and artists to [LRCLIB](https://lrclib.net). Song providers you install yourself may do more.

## How it works

- [Listening and coaching](docs/coaching.md): from sound to advice, and how well it does
- [What the research says](docs/lesson-research.md) about how beginners learn
- [Places in the club room](docs/stations.md), [how the room sounds](docs/sounds.md) and
  [writing on paper](docs/pages.md)

The guitar sound is a string model, the room is drawn by a small ray tracer in `room/`, and the notes are heard by a model
of our own together with Spotify's Basic Pitch.

## Thanks

Blunder uses [Basic Pitch](https://github.com/spotify/basic-pitch) by Spotify, a hand model by Amazon, and
[Blood](https://github.com/anomalyco/blood) by Anomaly. [THIRD_PARTY.md](THIRD_PARTY.md) has the details and licenses.

Blunder itself has no license yet. Until it does, you're welcome to read the code, but please ask before reusing it.
