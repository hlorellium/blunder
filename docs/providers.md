# Song Providers & Level Matching

Blunder keeps its core app offline and format-driven. To search external catalogs, ChordPro/MusicXML
folders, or personal song pipelines inside Blunder, place any executable script or binary in:

```
~/Library/Application Support/Blunder/providers/
```

Blunder runs each provider with a 10-second timeout and two subcommands: `search` and `install`.

## 1. `search`

Blunder invokes:

```sh
<provider> search '{"query":"river","known_chords":["Am","C","D","Em","G"],"max_new":1}'
```

The provider prints JSON on stdout:

```json
{
  "items": [
    {
      "id": "traditional-down-in-the-river-to-pray",
      "title": "Down in the River to Pray",
      "artist": "Traditional",
      "chords": ["Am", "C", "D", "G", "F"],
      "capo": 0,
      "has_lyrics": true
    }
  ],
  "error": ""
}
```

Blunder merges results across all installed providers, deduplicates by `(title, artist)`, and ranks
them against the chords you already know (`Ready now` → `1 chord away` → `Stretch`, preferring songs
with synced lyrics).

## 2. `install`

Blunder invokes:

```sh
<provider> install '{"id":"traditional-down-in-the-river-to-pray","out_dir":"/Users/.../Blunder/songs"}'
```

The provider writes `slug.song` (and optionally `slug.lrc`) into `out_dir` and prints JSON on stdout:

```json
{
  "ok": true,
  "files": ["/Users/.../Blunder/songs/traditional-down-in-the-river-to-pray.song", "/Users/.../Blunder/songs/traditional-down-in-the-river-to-pray.lrc"],
  "error": ""
}
```

Blunder validates every `.song` file with `parse_song` before adding it to the library; invalid
charts are rejected and deleted automatically.

## 3. Validating charts from a pipeline or agent

Any external script or agent can validate a `.song` file (and its sidecar `.lrc`) with Blunder's
exact parser:

```sh
./build/Blunder.app/Contents/MacOS/blunder --check-song path/to/my-song.song
```

Exits `0` with a summary (`bars`, `hits`, `capo`, `chords`, `sync`, `phrases`, `words`) on success,
or `1` with `Line N: <reason>` on error.

## Minimal Python provider skeleton

```python
#!/usr/bin/env python3
import json, os, sys

cmd, payload = sys.argv[1], json.loads(sys.argv[2])
if cmd == "search":
    print(json.dumps({"items": [], "error": ""}))
elif cmd == "install":
    out = os.path.join(payload["out_dir"], f"{payload['id']}.song")
    with open(out, "w") as f:
        f.write("title: Example\nbpm: 90\nAm | C | G | D\n")
    print(json.dumps({"ok": True, "files": [out], "error": ""}))
```
