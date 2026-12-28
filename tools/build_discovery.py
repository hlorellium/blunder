#!/usr/bin/env python3
"""
Builds a factual Blunder `discovery.json` from open MIR chord datasets (ChoCo / McGill Billboard /
Isophonics JAMS files) using a deterministic Capo Optimizer.

Usage:
    python3 tools/build_discovery.py /path/to/jams_dir -o "$HOME/Library/Application Support/Blunder/discovery.json"

Outputs factual metadata only: title, artist, playable open-shape chord set, optimal capo, meter, bpm.
No lyrics and no bar-by-bar arrangements are emitted.
"""
import argparse, glob, json, os, re, sys

SHARP_ROOTS = ["C", "C#", "D", "Eb", "E", "F", "F#", "G", "G#", "A", "Bb", "B"]
NOTE_TO_PC = {
    "C": 0, "B#": 0, "C#": 1, "Db": 1, "D": 2, "D#": 3, "Eb": 3, "E": 4, "Fb": 4,
    "F": 5, "E#": 5, "F#": 6, "Gb": 6, "G": 7, "G#": 8, "Ab": 8, "A": 9, "A#": 10, "Bb": 10, "B": 11, "Cb": 11,
}

# Mirrors `CHORDS` in chords.blood
BASICS_FRIENDLY = {"Em", "Am", "D", "C", "G"}
BASICS_OTHER = {"E", "A", "F", "Bm"}
OPEN_CHORDS = {
    "Em7", "Am7", "Dm", "E7", "A7", "D7", "G7", "C7", "B7", "Dm7", "Bm7",
    "Cmaj7", "Fmaj7", "Amaj7", "Dmaj7", "Gmaj7", "Cadd9", "Asus2", "Asus4",
    "Dsus2", "Dsus4", "Esus4", "G/B", "D/F#",
}
BARRE_CHORDS = {"F#m", "Gm", "Cm", "C#m", "G#m", "Bb", "B", "F#"}
ALL_KNOWN = BASICS_FRIENDLY | BASICS_OTHER | OPEN_CHORDS | BARRE_CHORDS

# Maps Harte chord qualities (ChoCo/Billboard) to Blunder's chord names
HARTE_QUAL = {
    "": "", "maj": "", "min": "m", "7": "7", "min7": "m7", "maj7": "maj7",
    "sus2": "sus2", "sus4": "sus4", "maj(9)": "add9", "maj6": "", "min6": "m",
}

def harte_to_blunder(label: str):
    label = label.strip()
    if not label or label in ("N", "X", "N.C."):
        return None
    # Strip inversion after `/` for discovery chord set
    base = label.split("/")[0]
    if ":" in base:
        root, qual = base.split(":", 1)
    else:
        root, qual = base, "maj"
    if root not in NOTE_TO_PC:
        return None
    q = HARTE_QUAL.get(qual)
    if q is None:
        # Collapse extended jazz chords like min9 -> m7, 9 -> 7 if recognizable
        if qual.startswith("min"): q = "m"
        elif qual.startswith("maj"): q = ""
        elif qual.startswith("7") or qual.startswith("9"): q = "7"
        else: return None
    return SHARP_ROOTS[NOTE_TO_PC[root]] + q

def transpose_chord(name: str, semitones: int) -> str:
    m = re.match(r"^([A-G][#b]?)(.*)$", name)
    if not m:
        return name
    pc = NOTE_TO_PC[m.group(1)]
    return SHARP_ROOTS[(pc + semitones) % 12] + m.group(2)

def friendliness(ch: str) -> int:
    if ch in BASICS_FRIENDLY: return 14
    if ch in ("E", "A"): return 12
    if ch in OPEN_CHORDS: return 9
    if ch in ("F", "Bm"): return 6
    if ch in BARRE_CHORDS: return 2
    return -15

def best_capo(chords, max_capo=7):
    best_c, best_score, best_out = 0, -10**9, list(chords)
    for capo in range(max_capo + 1):
        shifted = [transpose_chord(c, -capo) for c in chords]
        score = sum(friendliness(c) * 10 for c in shifted) - capo
        if score > best_score:
            best_c, best_score, best_out = capo, score, shifted
    return best_c, best_out

def extract_jams(path: str):
    data = json.load(open(path, "r", encoding="utf-8"))
    meta = data.get("file_metadata", {})
    title = (meta.get("title") or "").strip()
    artist = (meta.get("artist") or "").strip()
    if not title or not artist:
        return None
    chords = []
    meter, bpm = "4/4", 90
    for ann in data.get("annotations", []):
        ns = ann.get("namespace", "")
        if ns in ("chord_harte", "chord"):
            for obs in ann.get("data", []):
                c = harte_to_blunder(str(obs.get("value", "")))
                if c and c not in chords:
                    chords.append(c)
        elif ns == "tempo" and ann.get("data"):
            try: bpm = max(40, min(220, int(round(float(ann["data"][0]["value"])))))
            except Exception: pass
    if len(chords) < 2 or len(chords) > 8:
        return None
    capo, playable = best_capo(chords)
    # Only include songs whose transposed chord set is 100% in Blunder's chord book
    if not all(c in ALL_KNOWN for c in playable):
        return None
    return {
        "title": title, "artist": artist, "chords": playable,
        "capo": capo, "meter": meter, "bpm": bpm, "feel": "", "tags": ["mir"],
    }

def main():
    ap = argparse.ArgumentParser(description="Build Blunder discovery.json from JAMS chord annotations.")
    ap.add_argument("jams_dir", help="Directory containing .jams files (ChoCo / Billboard / Isophonics)")
    ap.add_argument("-o", "--out", required=True, help="Output discovery.json path")
    args = ap.parse_args()

    out, seen = [], set()
    for path in sorted(glob.glob(os.path.join(args.jams_dir, "**", "*.jams"), recursive=True)):
        try:
            entry = extract_jams(path)
        except Exception:
            continue
        if not entry:
            continue
        key = (entry["title"].lower(), entry["artist"].lower())
        if key in seen:
            continue
        seen.add(key)
        out.append(entry)

    os.makedirs(os.path.dirname(os.path.abspath(args.out)), exist_ok=True)
    with open(args.out, "w", encoding="utf-8") as f:
        json.dump(out, f, indent=2)
    print(f"Wrote {len(out)} verified guitar songs to {args.out}")

if __name__ == "__main__":
    main()
