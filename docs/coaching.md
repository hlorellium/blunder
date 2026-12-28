# Listening and coaching

## Try a repair

Run the app with a temporary practice folder. The simulated player learns full C, plays the B one fret high, skips the G twice, then plucks it and plays the chord again.

```sh
./make-app.sh
BLUNDER_HOME="$(mktemp -d)" build/Blunder.app/Contents/MacOS/blunder --pretend --repair --engine strings
```

To hear the bass correction, replace `--repair` with `--range`. The simulated player plays D across all six strings. Low E and A turn red, and D lights up as the starting point. The next strum uses just the four thinnest strings.

With a real guitar, choose full C in Chords. Play each string, then let the side of your middle finger touch the G on two downstrokes. If the G is hard to hear, Blunder asks for that string alone. **Show finger** lifts and replaces the neighbouring finger. **Compare** plays the last strum, the reference chord and, when applicable, the target string. **Back to chord** keeps the stars already earned.

The comparison clip lives in memory for the current lesson. A new whole-chord attempt replaces it. The microphone is ignored during playback. Switching input clears the clip and the tuning profile. Explicit recordings and the guitar test still save audio locally.

## From sound to advice

A settled strum gets one judgement shared by lessons, changes, songs and recordings.

1. **Listen.** `Ear.listen` captures the engine, capo, relative note levels, open-string evidence and leading chord candidate within the current vocabulary. These stay the same whichever shape is being checked.
2. **Check the requested shape.** `Hearing` keeps the target from the start of the strum and tracks whether recognition held. The adapter in `observations.blood` uses that shape to resolve ambiguous pitches and harmonics. It produces six `StringObservation` values with a possible fret, presence, attack and decay. The adapter is where a new model can supply better estimates. The rest of the system consumes `Heard` without access to the microphone, spectrum or model scores.
3. **Compare.** `Heard.compare` in `assessment.blood` records all six findings. Two matching strings anchor a correction. With several disputed pitches and no stable chord match, Blunder leaves the fingering uncertain. A clear, fresh attack below the starting string can still establish a bass overshoot. A lingering bass, an unknown attack, an optional string or a shared pitch earns no penalty of its own.
4. **Grade.** `Assessment.grade` in `judge.blood` returns the verdict and its reason. A recognized C with two clear fret errors is partial even when choosing one finger to correct would be arbitrary.
5. **Respond.** Coaching and progression are separate decisions. `Assessment.coach` in `teaching.blood` prioritizes the starting string, then a single definite fret problem, then a single weak note. `progression.blood` determines which events move each exercise on. Wait mode can use an early match before the full judgement arrives. Keep Up follows the beat through misses. A late judgement still belongs to the original target.

| Judgement | Meaning | Lesson or chord change | Song |
| --- | --- | --- | --- |
| Clean | The chord, with nothing that surely shouldn't be there | Earns a star | Goes on |
| Partial | The chord, with an extra low string, an open string or a wrong fret | No star, and says what to fix | Goes on. Three of the same are mentioned at the end |
| Wrong | Clearly something else | No star, ends the run | Waits, when it waits for you |
| Unsure | Too little to go by | Earns nothing, costs nothing | Waits, when it waits for you |

A string that is hard to hear is only advice. On a real guitar that check is wrong too often to take a star away. An easy shape may leave out a string that the full shape has open, such as the A in Am. Ringing that one is no mistake.

Replay a saved recording to compare the original grades with the current ones.

```sh
build/Blunder.app/Contents/MacOS/blunder --replay "$HOME/Library/Application Support/Blunder/takes/"*.json
```

Recordings from before 28 December 2026 don't say which shapes were asked for. Add `--easy` if they were the easy ones.

### Regrade without the microphone or model

Export the evidence once, then rerun the comparison, grading and teaching rules on exactly those observations. The first command reads the WAV and the target list. The second reads only the exported JSON lines. Both leave the original recordings and progress alone.

```sh
app=build/Blunder.app/Contents/MacOS/blunder
"$app" --replay "$HOME/Library/Application Support/Blunder/takes/"*.json --explain > build/strums.jsonl
"$app" --regrade build/strums.jsonl > build/regraded.jsonl
diff -u build/strums.jsonl build/regraded.jsonl
```

Each line describes one settled attack. The file, target timestamp and strum number identify it. String arrays and the optional focus run from low E at index 0 to high E at index 5. Levels start at MIDI 40. The chord candidate is the ear’s best independent guess, while `recognized` records the sustained match to the requested chord. `credit` is the practice decision and `matched` is the settled song match. The trace describes this replay, so it can differ from what the live microphone heard. Regrade rejects an incompatible version or voicing. Rerun the audio step to evaluate a different model, recognition threshold or shape.

Compare both listening engines against an earlier build with the following command.

```sh
./validate.sh --compare
```

It builds the last commit next to the current code and judges your recordings, known strums and test strums with both. Name a commit to compare with an older version. It says what changed, not which of the two is right.

## What it remembers

Each day keeps what let a chord down and how long each change took (`memory.blood`). It is part of `progress.json`, so it has the same backup and the same recovery from damage. It is saved every five seconds while there is something new.

- **Chords** keep separate counts of recognized, clean, wrong and unsure strums. A recognized strum can contribute several findings to the diary even when the teacher mentions only one. Two extra bass strings count as one overshoot. Weak notes stay tentative. A wrong chord adds no credit or string counts to the requested shape.
- **Changes** are timed separately in each direction, from one clean chord to the next. Both live practice and newly imported recordings treat a partial or wrong strum as a retry. An unsure strum leaves the first try intact. A gap of 30 seconds or more is a pause and has no time.
- The easy and the full shape of a chord are kept apart.

After a lesson, after a set of changes and at the end of the day, Blunder says what got better since the last day with enough playing: six strums of a chord, or five changes. For a chord, the old rate has to predict at least three more slips than there were. A change has to be a fifth faster, by the time in the middle, and by at least 0.4 seconds. Slips that aren't sure are never used for this, and nothing is said when something got worse.

## What counts

- A lesson separates chord recognition from evidence for each string. A faint note can mean a missed string, a quiet string or a mute. The hand demonstrates a possible adjustment. It cannot determine the player's actual finger position.
- A repair needs two matching issues within four strums with no clear intervening observation of the note. A correct isolated pluck must sustain. The next chord can confirm the repair. Three more attempts are allowed before another interruption.
- The tuner samples clear, steady open strings. A quieter string gets a more conservative threshold. The profile belongs to the current input session.
- A change set tracks first tries and elapsed time by direction. After a set the player can watch the more difficult direction slowly. Gaps of eight seconds or more do not affect that comparison.
- Wait mode offers a correction on a stalled chord. Timed songs keep playing and can summarize a consistent timing bias after a performance. Attack timing uses sample position, microphone timestamps and an estimate of speaker queue delay. Hardware latency still varies.
- Rhythm requires 16 distinct on-time strokes and two complete bars. A skipped arrow or an extra stroke on a rest costs that bar. The microphone checks timing. The arrows show the intended stroke direction.

## How the app checks a strum

For each attack, the app keeps three snapshots of the spectrum it already computes. At 48 kHz their centres are about 43, 107 and 192 ms into the strum. Each string gets a presence score from its first six harmonics in those windows and an estimate of interference from other strings. This small model runs locally with either the strings or neural engine. The chroma baseline does not give string corrections.

A second check fits the six strings together, allowing a lower string to explain the harmonics of a higher one. Clear notes in the tuner and the lesson supply the harmonic balance of an open string and its most recent fretted note. These measurements stay in the current input session. The model weights stay fixed.

- **Extra bass** requires evidence of a fresh attack below the shape. A second attack in a slow sweep can still use the reference from before the first pick. Several extra bass strings get one correction. The check assumes those strings are open and only covers strings below the intended starting string.
- **Hard to hear** means the expected note was too weak to pick out. An octave needs stronger evidence because a lower string may be ringing at the same frequency. A clear note that falls away rapidly can get a different prompt to let it ring.
- **Uncertain** evidence can leave a string unmarked. The app avoids singling out one finger when two strings are meant to play the same pitch or several different problems compete. An unintended open string can also coincide with a correct note elsewhere, making the cause ambiguous.

## Reproduce the string benchmark

Use the six single-string WAV files listed in `bench/make_strums.py` under `.cache/validation`. The benchmark requires Python 3 and NumPy. Set `PYTHON` to a Python executable with NumPy installed if needed.

```sh
./validate.sh --range
```

The script rebuilds Blunder and checks two sets of 492 clips each. It uses the first four ranked plucks per recording for development and the next four for a separate check. Both sets use the same source recordings. Each includes the 16 distinct beginner shapes, every single omission and every nonempty combination of extra open bass strings. Each case runs as a downstroke, upstroke, slow sweep, and a strum with noise and reflections. A bass cue has to match the entire changed set to count. The omission clips leave a note out completely. They do not measure every kind of physical mute.

To refit the model, run `python3 -B bench/train_strings.py`. This replaces `string_model.blood`. Training uses 5,760 synthesized strums and evaluates another 640, independently of the recorded plucks. The training script fixes the random seed and varies timing, pitch, capo, tone, loudness, noise and mic filtering. The shipped app requires neither Python nor the training data.

### Measured results

The development clips guided the decision thresholds. The reserve clips used different plucks and a different mixing seed. Both runs started without an instrument profile. The new results count exact corrections. The previous version scored the focused string only.

| Set | Engine | Extra bass | Omitted string | False corrections on clean clips |
| --- | --- | ---: | ---: | ---: |
| Development | Neural | 148/148 | 256/280 | 0/64 |
| Development | Strings | 148/148 | 252/280 | 0/64 |
| Reserve | Neural | 148/148 | 258/280 | 0/64 |
| Reserve | Strings | 146/148 | 257/280 | 0/64 |

The strings engine named the wrong mistake once, on the development set. Open strings that the full shape has are left out of the extra bass clips, so there are fewer than before.

These clips are much easier than a real beginner's guitar. On one recording of 18 D attempts, the neural engine reported a fresh A string on 14. It graded 13 partial and one wrong. It also reported the high E string present on all 18. These are model observations and still need independent string labels. Of 15 strums that were asked for as clean, 9 still get some correction. Nobody has checked by ear how many of those are fair.

## Stroke Check

Open **Recordings → Stroke Check**. Rest your fretting fingers lightly across all six strings for muted strokes. For ringing strokes, hold Em. Wait for **Play**, follow the requested arrow, and keep the return motion clear of the strings on isolated attempts. Use **Redo last** after an accidental stroke or a noise trigger, **Skip** to move on, or **Review now** to end early. Completed attempts stay on this Mac. The review page plays each clip and shows the requested direction and the average spectral centre over the first and last 20 ms of the attack.

The full exercise has 108 prompts. First come 15 downstrokes and 15 upstrokes with each articulation. Then each articulation gets two eight-stroke alternating runs at 60 and 100 BPM, followed by eight randomly ordered strokes balanced by direction. Play eighth notes through each run. The next visual cue follows the previous attack. The tempo is a target, and the actual intervals are saved. A miss does not move the prompt ahead. An alternating interval more than 35% away from the target sets `spacing_warning` and appears on the review page. Check for skipped or doubled triggers before using those labels. `direction.blood` can learn down from up out of these sessions, one for learning and a later one to check it. Nothing in the app uses it yet, and no direction is scored.

### Inspecting the recordings

Each session under `stroke-checks` contains paired `stroke-N.wav` and `stroke-N.json` files. The JSON index starts at zero. The requested direction, articulation, block and target BPM live under `prompt`. These describe instructions only. Keep them separate from the audio features and independently check the player's motion before treating a clip as verified. `interval` measures samples between coarse triggers within a block. Demo sessions are marked and use a simulated percussion sound for both muted directions. Exclude them from real-player datasets.

Each WAV is a 240 ms mono clip at 48 kHz, with 80 ms before the coarse trigger. The analyser refines the onset from short-term changes in the waveform and measures 51 Hann-windowed spectra, 8 ms wide and spaced 2 ms apart through the first 100 ms. Frames contain RMS level, positive spectral flux, power-weighted centroid in Hz and relative power below 800 Hz, from 800 Hz to 3 kHz and from 3 to 12 kHz. The profile includes the onset sample, peak, near-clipping count, background difference RMS and a flag for a distinct attack. Quiet and clipped clips remain available for inspection.

Recompute profiles from WAVs alone with the following command. Each output line corresponds to one input in argument order.

```sh
app=build/Blunder.app/Contents/MacOS/blunder
"$app" --stroke-profiles "$HOME/Library/Application Support/Blunder/stroke-checks/"*/*.wav > build/strokes.jsonl
```

For future evaluation, hold out whole sessions and players. Compare muted and ringing results separately. Check randomized prompts as a safeguard against learning the order of the exercise. Neither the requested arrow nor its position, tempo or neighbouring strokes belongs in the audio features.

## String Check

Open **Recordings → String Check · D**. Use standard tuning with no capo and the full D shape. Strum once per prompt. For a mute, lightly touch the string without pressing it to a fret. For a skip, keep the full shape and miss the high E with the pick. For a damped note, sound it first and then stop just that string. Let the other strings continue.

The exercise starts with five attempts each at clean D, muted high E, skipped high E, quickly damped high E and muted B. It ends with ten natural strums alternating Em and D. The first and fourth attempts of each controlled group ask for a separate pluck of the relevant string. Keep the same grip. If the pluck is too quiet to trigger recording, choose **Keep strum without pluck**. Redo a moved grip, skip a prompt, or finish early after any completed trial.

Tap a result to replay its strum. Each session has a local folder under `string-checks`, with one JSON file per completed trial, a strum WAV and any isolated pluck WAV. The trial stores the requested action, isolated pitch check and per-engine observations separately. A prompt indicates intent. A pluck can check the held shape but cannot establish whether the pick reached a string during the preceding strum. Demo session names start with `demo-`. Exclude those from real-player evaluations and hold out entire sessions when tuning the detector.

To compare original and current predictions on the same recordings, run

```sh
app=build/Blunder.app/Contents/MacOS/blunder
"$app" --bench-strings "$HOME/Library/Application Support/Blunder/string-checks/"*/*.json
```

The report shows one row per trial and engine. An unchecked pluck is missing evidence. Unavailable predictions can mean no settled attack or no model. The report leaves the files alone.

### How sustain is measured

The fast grade uses the original three observations. Two further FFT windows centred near 363 and 661 ms can refine lesson feedback and replay evidence. Each uses the same attack ID. The next attack ends collection. A later update never adds an attempt or revises a star.

For pitches clear of overlapping harmonics, the detector compares the absolute fundamental against its early peak near 107 or 192 ms. The trace stores normalized initial strength and the fractions retained at each available later window. A fresh, initially strong note below 8% of its early amplitude at the first late window can trigger a fade hint if another note retains at least 35%. These are provisional heuristics. The later window records longer sustain without penalizing natural decay. Quiet or missing pitch evidence alone cannot distinguish a skipped string from a percussive mute. The teacher can request an isolated check after repeated fades. Firm fret and bass corrections take priority.

## Check it against single strings

In Recordings, **Are your corrections fair?** asks for ten strums: Em, Am, D, C and G, twice. After each one you hold still and pluck its strings one by one. A single string is much easier to hear than six at once, and it is heard another way, by its pitch. So the plucks say which corrections were fair, and which muted strings were missed.

A string can ring by itself and still have been skipped by the strum, so an "unfair" correction is not always wrong. Plucks also can't tell whether the strum touched a string that isn't in the chord. Those lines ask you to listen instead.

The strums are kept in `known-strums`, in the app's folder. To score them again after a change to the listening:

```sh
./validate.sh --known
```

## Check the advice

Run the release tests with `blood test --release`. For the audio benchmark, use the same six isolated string recordings in `.cache/validation` as `validate.sh --engines`.

```sh
clips="$(mktemp -d)"
for condition in clean detuned uneven slow noise laptop wrong-lifted wrong-fret hard-muted hard-extra
do
    python3 bench/make_strums.py .cache/validation "$clips" "$condition" --strings
done
build/Blunder.app/Contents/MacOS/blunder --bench-coach "$clips"/*.wav
```

The optional suffix in `full-C_hard-muted_0_s3.wav` identifies the changed strings, numbered 0–5 from low E. Unlabelled mistakes are skipped. A correct cue identifies a changed string and the issue category. Incorrect cues include any specific correction on a clean example. No cue means the app made a decision without naming a string. No decision means the lesson never settled on the attempt. The constructed recordings exercise repeatability. They cannot establish accuracy on live players.

For real takes, use **Recordings → Test with my guitar**. The final C prompts test a muted G, an extra low E and the B string played one fret high. The results page scores those three by the correction given. To replay labelled takes offline, pass the WAVs from Blunder's `test-strums` folder to `--bench-coach`.
