#!/bin/sh
# Media & video validation runner for Blunder.
#
# Usage:
#   ./validate.sh path/to/video.mp4                     # inspect detected strings, chords, strums
#   ./validate.sh "https://youtube.com/watch?v=..."     # download audio from YouTube & validate
#   ./validate.sh path/to/low-e.mov --expect-string E2  # assert string recognition
#   ./validate.sh path/to/em.m4a --expect-chord Em      # assert chord recognition
#   ./validate.sh path/to/song.mp4 --song 3-ode-to-joy --mode play --min-score 70
#   ./validate.sh --self-test                           # run built-in synthetic acoustic suite
#   ./validate.sh --range                               # check missing and extra string corrections
#   ./validate.sh --known                               # which corrections were fair, by your single strings
#   ./validate.sh --compare [commit]                    # which of your strums are judged differently since then
#   ./validate.sh --engines                             # score every recognition engine side by side
#   ./validate.sh --benchmark                           # run cached real-YouTube guitar benchmark
set -eu
cd "$(dirname "$0")"
PATH="$HOME/.local/bin:$PATH"

if [ "${1:-}" = "--range" ]; then
  # Use a fresh practice folder so the exercise never changes the player's progress.
  PATH="$HOME/.blood/bin:$PATH"
  python="${PYTHON:-python3}"
  # Mix into empty folders so clips retired by the label rules cannot
  # leak into this run through an older cache.
  run=$(mktemp -d)
  trap 'rm -rf "$run"' EXIT
  "$python" -B bench/range_cases.py .cache/validation "$run/range"
  "$python" -B bench/range_cases.py .cache/validation "$run/range-reserve" --reserve
  ./make-app.sh
  export BLUNDER_HOME="$run/practice"
  mkdir -p "$BLUNDER_HOME"
  for folder in range range-reserve; do
    echo "$folder"
    build/Blunder.app/Contents/MacOS/blunder --bench-coach "$run/$folder"/*/*.wav
  done
  exit 0
fi

if [ "${1:-}" = "--known" ]; then
  # Scores the current source against the strums saved by "Are your corrections fair?" in the app.
  PATH="$HOME/.blood/bin:$PATH"
  known="${BLUNDER_HOME:-$HOME/Library/Application Support/Blunder}/known-strums"
  ls "$known"/*.json >/dev/null 2>&1 || { echo "No strums yet. In Blunder, choose Recordings, then Are your corrections fair?"; exit 1; }
  mkdir -p .cache
  blood build -o .cache/blunder-known >/dev/null
  .cache/blunder-known --bench-known "$known"/*.json
  exit 0
fi

if [ "${1:-}" = "--compare" ]; then
  # Judges every strum you saved twice, with the code as it is now and as it was at a commit (the last one, unless
  # you name another), and lists what changed. Your recordings are only read.
  PATH="$HOME/.blood/bin:$PATH"
  sha=$(git rev-parse --short "${2:-HEAD}^{commit}")
  mine="${BLUNDER_HOME:-$HOME/Library/Application Support/Blunder}"
  set --
  for f in "$mine"/takes/*.json "$mine"/known-strums/*.json "$mine"/test-strums/*.wav; do [ -f "$f" ] && set -- "$@" "$f"; done
  [ $# -gt 0 ] || { echo "No recordings yet."; exit 1; }
  dir=.cache/compare
  mkdir -p "$dir"
  git grep -q 'fn list_judgements' "$sha" -- bench.blood || { echo "Commit $sha is from before recordings could be compared."; exit 1; }
  if [ ! -x "$dir/blunder-$sha" ]; then
    old=$(mktemp -d)
    trap 'rm -rf "$old"' EXIT
    git archive "$sha" | tar -x -C "$old"
    here=$PWD
    (cd "$old" && blood build --release -o "$here/$dir/blunder-$sha" >/dev/null)
  fi
  blood build --release -o "$dir/blunder-now" >/dev/null
  for engine in neural strings; do
    "$dir/blunder-$sha" --judgements --engine $engine "$@" > "$dir/old-$engine.txt" &
    a=$!
    "$dir/blunder-now" --judgements --engine $engine "$@" > "$dir/new-$engine.txt" &
    wait $! || { echo "The current code could not judge them ($engine)."; exit 1; }
    wait $a || { echo "Commit $sha could not judge them ($engine)."; exit 1; }
  done
  cat "$dir"/old-neural.txt "$dir"/old-strings.txt > "$dir/old.txt"
  cat "$dir"/new-neural.txt "$dir"/new-strings.txt > "$dir/new.txt"
  python3 bench/compare.py "$dir/old.txt" "$dir/new.txt" "$sha"
  exit 0
fi

if [ "${1:-}" = "--engines" ]; then
  # Scores the current source, not the installed app. Strums saved by "Test with my guitar" in the
  # app count too.
  PATH="$HOME/.blood/bin:$PATH"
  strums=.cache/strums
  scores=.cache/scores
  mkdir -p "$strums" "$scores"
  blood build -o .cache/blunder-bench >/dev/null
  conditions="clean detuned uneven slow noise laptop wrong-lifted wrong-buzz wrong-fret wrong-open hard-muted hard-extra"
  for c in $conditions; do
    (
      [ -f "$strums/easy-A_${c}_2.wav" ] || python3 bench/make_strums.py .cache/validation "$strums" "$c"
      .cache/blunder-bench --bench "$strums"/*_"$c"_*.wav > "$scores/$c"
    ) &
  done
  wait
  for c in $conditions; do cat "$scores/$c"; done | python3 bench/table.py "Mixed from single-string recordings"
  mine="${BLUNDER_HOME:-$HOME/Library/Application Support/Blunder}/test-strums"
  if ls "$mine"/*.wav >/dev/null 2>&1; then
    .cache/blunder-bench --bench "$mine"/*.wav | python3 bench/table.py "Your guitar"
  fi
  exit 0
fi

BIN="./build/Blunder.app/Contents/MacOS/blunder"
if [ ! -x "$BIN" ]; then
  echo "Building Blunder.app first..."
  ./make-app.sh
fi

convert_to_wav() {
  src="$1"
  dst="$2"
  if command -v ffmpeg >/dev/null 2>&1; then
    ffmpeg -y -v error -i "$src" -ac 1 -ar 48000 -sample_fmt s16 "$dst"
  else
    afconvert -f WAVE -d LEI16@48000 -c 1 "$src" "$dst"
  fi
}

if [ "${1:-}" = "--self-test" ]; then
  TMP="$(mktemp -d)"
  trap 'rm -rf "$TMP"' EXIT
  echo "Generating acoustic validation media fixtures in $TMP..."
  python3 - "$TMP" <<'PY'
import math, os, struct, sys, wave

out_dir = sys.argv[1]
RATE = 48000

def write_wav(path, samples):
    with wave.open(path, "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(RATE)
        frames = bytearray()
        for s in samples:
            v = max(-1.0, min(1.0, s))
            frames += struct.pack("<h", int(v * 32767))
        w.writeframes(frames)

def acoustic_string(freq, secs, weak_fundamental=False, noise=0.002):
    n = int(RATE * secs)
    out = [0.0] * n
    # Realistic harmonic balance: acoustic low E has weaker f0 than 2*f0.
    amps = [0.16, 0.38, 0.22, 0.12, 0.06] if weak_fundamental else [0.42, 0.28, 0.16, 0.08, 0.04]
    rng = 1234567
    for i in range(n):
        t = i / RATE
        attack = min(1.0, t * 220.0)
        v = 0.0
        for h, a in enumerate(amps, start=1):
            v += a * math.sin(2.0 * math.pi * freq * h * t) * math.exp(-t * (1.2 + h * 0.7))
        rng = (rng * 1664525 + 1013904223) & 0xFFFFFFFF
        rn = ((rng >> 16) / 32768.0 - 1.0) * noise
        out[i] = v * attack + rn
    return out

def midi_hz(m):
    return 440.0 * (2.0 ** ((m - 69.0) / 12.0))

def acoustic_chord(midis, secs):
    n = int(RATE * secs)
    out = [0.0] * n
    for idx, m in enumerate(midis):
        offset = int(idx * 0.012 * RATE)
        sig = acoustic_string(midi_hz(m), secs - idx * 0.012, weak_fundamental=(m <= 45), noise=0.0005)
        for i, s in enumerate(sig):
            if offset + i < n:
                out[offset + i] += s * 0.35
    return out

# 1. Low E with realistic weak fundamental + room noise
write_wav(os.path.join(out_dir, "low_e.wav"), acoustic_string(82.40689, 2.0, weak_fundamental=True))
# 2. High E string
write_wav(os.path.join(out_dir, "high_e.wav"), acoustic_string(329.6276, 2.0, weak_fundamental=False))
# 3. Em chord (E2, B2, E3, G3, B3, E4)
write_wav(os.path.join(out_dir, "chord_em.wav"), acoustic_chord([40, 47, 52, 55, 59, 64], 2.0))
# 4. Am chord (A2, E3, A3, C4, E4)
write_wav(os.path.join(out_dir, "chord_am.wav"), acoustic_chord([45, 52, 57, 60, 64], 2.0))
PY

  # Convert through afconvert to verify the exact macOS media conversion pipeline too.
  for f in low_e high_e chord_em chord_am; do
    convert_to_wav "$TMP/${f}.wav" "$TMP/${f}_48k.wav"
  done

  "$BIN" --analyze "$TMP/low_e_48k.wav" --expect-string E2
  "$BIN" --analyze "$TMP/high_e_48k.wav" --expect-string E4
  "$BIN" --analyze "$TMP/chord_em_48k.wav" --expect-chord Em
  "$BIN" --analyze "$TMP/chord_am_48k.wav" --expect-chord Am
  echo "=== ALL SELF-TESTS PASSED ==="
  exit 0
fi

if [ "${1:-}" = "--benchmark" ]; then
  CACHE=".cache/validation"
  mkdir -p "$CACHE"
  fetch_cached() {
    id="$1"
    wav="$CACHE/${id}.wav"
    if [ ! -f "$wav" ]; then
      echo "Fetching YouTube clip $id into $CACHE..." >&2
      tmp="$(mktemp -d /tmp/blunder-yt-XXXXXX)"
      yt-dlp -q --no-warnings --no-playlist -f "bestaudio[ext=m4a]/bestaudio[ext=mp4]/bestaudio" -o "$tmp/src.%(ext)s" "https://www.youtube.com/watch?v=$id"
      src="$(ls "$tmp"/src.* | head -n 1)"
      convert_to_wav "$src" "$wav"
      rm -rf "$tmp"
    fi
    echo "$wav"
  }

  passed=0
  failed=0
  run_case() {
    label="$1"
    id="$2"
    shift 2
    wav="$(fetch_cached "$id")"
    echo ""
    echo ">>> BENCHMARK: $label ($id)"
    out_file="$(mktemp /tmp/blunder-out-XXXXXX)"
    if "$BIN" --analyze "$wav" "$@" > "$out_file"; then
      grep -E "^(Top |Check |Active )" "$out_file" || true
      passed=$((passed + 1))
    else
      grep -E "^(Top |Check |Active )" "$out_file" || true
      failed=$((failed + 1))
    fi
    rm -f "$out_file"
  }

  # All 6 open guitar strings (real YouTube recordings)
  run_case "String E2 (low E)"  "0JhHNCUL3io" --expect-string E2
  run_case "String A2 (A)"      "7mbgnY36fHc" --expect-string A2
  run_case "String D3 (D)"      "tTIy5naytiw" --expect-string D3
  run_case "String G3 (G)"      "HzreLtw7NxM" --expect-string G3
  run_case "String B3 (B)"      "xvFr2xU_-R0" --expect-string B3
  run_case "String E4 (high E)" "ewPnnBvei1k" --expect-string E4

  # Real acoustic open chord lessons (with speech + strumming)
  run_case "Chord Em"           "EpPCfJzRiYU" --expect-chord Em
  run_case "Chord Am"           "3q8vFUe9vEc" --expect-chord Am
  run_case "Chord D"            "D7Mgwug0Kzk" --expect-chord D

  echo ""
  echo "=== BENCHMARK SCORECARD: $passed passed, $failed failed ==="
  [ "$failed" -eq 0 ]
  exit $?
fi

if [ $# -lt 1 ]; then
  echo "Usage: ./validate.sh <audio-or-video-file-or-url> [--expect-string E2] [--expect-chord Em] [--song 3-ode-to-joy --mode play --min-score 70]"
  echo "       ./validate.sh --self-test"
  echo "       ./validate.sh --benchmark"
  exit 1
fi

INPUT="$1"
shift
TMP_DIR="$(mktemp -d /tmp/blunder-val-XXXXXX)"
trap 'rm -rf "$TMP_DIR"' EXIT
TMP_WAV="$TMP_DIR/audio.wav"

case "$INPUT" in
  http://*|https://*)
    if ! command -v yt-dlp >/dev/null 2>&1; then
      echo "ERROR: yt-dlp is required for URLs. Install it to ~/.local/bin/yt-dlp or via Homebrew."
      exit 1
    fi
    echo "Downloading audio from $INPUT..."
    yt-dlp -q --no-playlist -f "bestaudio[ext=m4a]/bestaudio[ext=mp4]/bestaudio" -o "$TMP_DIR/source.%(ext)s" "$INPUT"
    SRC="$(ls "$TMP_DIR"/source.* | head -n 1)"
    convert_to_wav "$SRC" "$TMP_WAV"
    ;;
  *)
    convert_to_wav "$INPUT" "$TMP_WAV"
    ;;
esac

"$BIN" --analyze "$TMP_WAV" "$@"
