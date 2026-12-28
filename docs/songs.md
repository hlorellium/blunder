# Adding your own songs

A song is a plain text file ending in `.song`. Drop it, or a folder of them, onto the Blunder window, or use
**Add a song** on the Songs board. Blunder copies it into your songs folder and never writes over a song that is
already there.

```
title: My song
artist: Me
bpm: 88
strum: D-D-DUD-

[Verse]
Am | C D | Am | G
> words for bar one | bar two | bar three | bar four
```

- A line of chords is a row of bars, split by `|`. Chords in the same bar share it evenly, or take explicit beats like `Am:2.5 G:1.5` for syncopated pushes.
- A dot holds the chord before it: `Am . . G` is three beats of Am and one of G.
- `N.C.` or `-` is a rest with no chord, and `~` after a chord (`G~`) strums once and lets it ring.
- `[Verse]` starts a section you can practise on its own. Add `@ 0:14.2` (`[Verse] @ 0:14.2`) or `offset: 4.2` to anchor the Beat Map for drift-free `.lrc` lyrics.
- `>` gives the words for the row above it, and `*` its melody. Blunder teaches a melody from sheet music, a bar at a time; once the player knows it, it opens in the book. A sidecar `.lrc` file (standard or enhanced word-synced `<mm:ss.xx>`) beside the `.song` file syncs automatically via the Beat Map.
- `strum:` has two places to a beat: `D` down, `U` up, `X` muted chuck, `b` bass pluck, `-` nothing. A strum at the top is for the whole song. One
  under a `[Section]` is for that section, every time it comes back.
- `time:` can be `4/4`, `3/4` or `6/8`, and goes above the first bar. Without it a song is in 4/4.
- Optional musical headers: `capo:` (`0`–`12`, shifts the ear and band while keeping shapes in open position), `key:`, `tuning:` (`standard`, `drop-d`, `eb`, `dadgad`, or six notes like `D2 A2 D3 G3 B3 E4`), and `swing:` (`0`–`0.35`).

If something can't be read, Blunder says which line and why, and leaves the song out.

## 3/4 and 6/8

```
title: A waltz              title: A rolling one
time: 3/4                   time: 6/8
bpm: 90                     bpm: 60
strum: D-D-D-               strum: D-DU-U

G . D | C | G               Am | C | D . . F . .
```

Both have six places in a strum. In 3/4, `bpm` counts the three beats of a bar. In 6/8 it counts the two you tap
your foot to. A bar with six shares in 6/8 has one for each eighth note.

Other times and a time that changes during a song aren't supported yet.

## Chords

Blunder knows the chords in `chords.blood`. A song can bring others, or its own way to play one of them. Put the
line above the first bar that uses it:

```
chord: C9 x32333 021344
```

That is the name, then the fret on each string from the low E to the high E (`x` isn't played, `0` is open), then
the finger on each string (`0` is none). You can leave the fingers out for shapes of up to four fingers. Frets go
up to 7.

To add a chord to Blunder itself, add one line to `CHORDS` in `chords.blood`, written the same way:

```
Known { name: "Cadd9", full: "x32030 021030" },
```

The tests check that the notes belong to the chord and that Blunder can hear it.

## Offline lyrics

Choose **Songs → Get missing lyrics** to look up chord charts on [LRCLIB](https://lrclib.net).
Only the title and artist go to LRCLIB. Blunder skips melody charts, charts with words or missing
metadata, and existing lyric files. It saves the first synced match with the same title and artist
(ignoring case). You can play offline after that.

Use **Open the songs folder** to see the files. For example, `demo.song` uses `demo.lrc`.
You can also put a UTF-8 synced file from [LRCGET](https://github.com/tranxuanthang/lrcget)
there yourself. Return to Songs to reload. To retry a different recording, move the old
`.lrc` out of the folder and supply your preferred file.

Use one timestamp per line, such as `[00:12.50]Here comes the rain`. If present, `[ti:]`
and `[ar:]` tags must match the chart. Blunder places the first line after an opening
`[Intro]` section, then estimates bars from the chart tempo and meter. Timing can drift
when the recording and arrangement differ. For precise placement, add `>` rows to the
chart. Those take precedence over the entire lyric file.

## Playing from the songbook

Open **Whole sheet** on a song’s board or while playing chords. Each page holds eight bars.
Wide windows show two pages together for longer songs. Use **One page** for a larger view.
The sheet turns with the music until you browse with the arrow keys. Choose **Follow** to catch up.

Select a section tab or drag across bars, including across the fold. For a longer passage, click the
first bar, turn the page and click the last bar. Choose **Practise loop** to play the marked range
on the guitar. The × beside the bar numbers clears the selection or loop.

Use **Show** to adjust the guidance without stopping. **R** toggles rhythm, **L** lyrics, **D** chord
shapes and **N** the next bar on the playing strip. In timed modes the pick tracks the beat and the
highlight follows the words. Blunder estimates word timing within a line unless the lyric file supplies
individual word timestamps. At your own pace, the chord stays in focus until you play it.
