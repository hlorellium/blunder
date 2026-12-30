# Places in the club room

The app is one room. A place is somewhere the eye goes to: the board, the club table, the amp, the tape recorder. Each
screen belongs to one place, and each place is described once.

## What a place is made of

| What | Where |
| --- | --- |
| Where the eye is, and what it looks at | one line in `room/stations.h` |
| What is there to see | `room/room.c`, drawn into `native/<name>.png` by `sh room/build.sh <name>` |
| Which screens are there | `App.station` in `station.blood` |
| What the player reads and presses there | a view file of its own, such as `amp_view.blood` |

Everything else follows from these: the picture's file, packing it into the app, the walk there and back, the light on the
paper, putting the guitar away, and when the words come into sight.

## Adding one

1. Add a line to `stations` in `room/stations.h`, and its `AT_` name before `STATION_COUNT`. If the eye faces something flat
   that stands free, such as a table top, give half its width and height. The floor and the walls are known already.
2. Model it in `room/room.c`. It is part of the room, so the board's picture shows it too. Render both:
   `sh room/build.sh board && sh room/build.sh <name>`.
3. Add it to `Station` in `station.blood`, in the same order, with its number, and say in `App.station` which screens are
   there. If the guitar is out of the way there, say so in `no_guitar`. If paper lies there, say in `paper_light` how much
   of the room's light falls on it. Copy its `at` into `Station.about`.
4. Write its view, and add it to the `match` in `draw_screen` (`view.blood`). The compiler asks for this one.
5. In `station_tests.blood`, press everything that can be pressed.

If one of these steps isn't enough, change how places work instead of adding an exception for the new one.

## Rules

- **Every walk starts or ends at the board.** So all there is to know is which corner and how near (`Eye`). A walk that is cut
  short turns round where it is.
- **There is one clock for the walk**, `Eye.walk`. The camera, the light and the words read it.
- **What is written on the board is on the board.** It moves with the board's picture (`App.step_seen`), is there until the
  cut, and is there again from the first frame back. Nobody sees it arrive or leave.
- **Paper lands, it never fades in.** Every sheet comes from outside the window, one just after another (`App.lands`,
  `Sheet.lands`). What belongs to an object, such as the amp's knobs, is simply there after the cut.
- **The eye settles on what there is to read.** With writing on it the board is sharp and the room behind is softer. Without,
  the board is as soft as the room.
- **The room never swings, and nothing dissolves.** On the way out the eye takes one small step straight ahead (`STEP` in
  `stations.h`), without turning, tilting or bobbing. In the middle of that movement the picture cuts to the other place,
  where the same movement comes to rest (`SETTLES`). Coming back is a cut at once, then the rest. `STEP`, `SETTLES` and the
  times stand in both `station.blood` and `stations.h`: keep them equal. The first version turned the view by 90 degrees in
  0.6 seconds, and a whole screen that turns makes people sick. This holds for everybody. Reduced motion is only the cut,
  with the paper already lying there.
- **Nothing starts by itself.** The view only moves when the player goes somewhere.
- **Only two pictures are in memory**, the board's and one corner's. Each takes 50 MB. A corner's is loaded as the walk
  starts, so more places don't take more memory.
- **The picture has what stays still, the app draws what moves.** Knobs are in the picture, and the mark on a knob is drawn by
  the app. Place it with `on_spot` and `press_spot`, measured on the picture when it is 1400 wide.
- **The guitar keeps every press in its area** (the `NECK_SLOT` surface). Lay that area where no words are. `press` in
  `station_tests.blood` fails if a control lies in it. Also press everything once in the running app: the tests don't run
  the native code.
- **No control without a job.** If it looks as if it can be pressed, it can.
- **The way back is always written down**, and Esc does the same.

## The table's tabs, and the room on Home

- Everything to look through is on the club table, under one row of tabs: Songs, Skills, Path, Diary (`table_top` in
  `table.blood`). The way back and Guitar · Ukulele are in that row and nowhere else. A tab is a `HomeTab`; Skills has five
  decks (`Deck` in `skills_view.blood`).
- Blunder listens only where something is played (`App.listens`). On Home and at the table the microphone is closed, so
  they say nothing about it.
- On Home, things in the picture can be pressed (`room_things` in `home_view.blood`). They show it without being looked for:
  they are sharp in a soft room, have a pale line round them. What is pointed at turns gold, lights up and gets a paper label with its name. Only that one
  does: a label on everything was clutter, and the things and the board already say it.
  All of it is also written on the board, and pointing at a word there lights the thing up (`Page.press_for`).
- Each thing says by itself what it is for, and no two say the same:

  | Thing | Leads to |
  | --- | --- |
  | The guitar's headstock, neck and body | Tune up, Chords, Rhythm |
  | A song on a music stand | Songs |
  | The notebook on the piano | Diary |
  | The tape recorder | Recordings |
  | The amp | Jam |
  | The instrument on the wall | swaps it with the one in the player's hands |

- Everything else in the room is only there to live in it: the poster, the clock, the books, the tea, the bag, the plant. It
  is soft, has quieter colours, and never looks like something to press, so no loose sheet music. The things to press are
  spread over the whole picture. Judge that with the guitar in front, since it covers the middle.
- Where the things are is `native/things.png`, from the ids in `thing` in `room/room.c`: red with the guitar on the wall, green
  with the ukulele. Run `sh room/build.sh things` when one of them moves, and check `litAt` in `scene.metal`, which tells them
  apart by where they are. The guitar in the player's hands isn't in that picture: `onGuitar` says where its parts begin.
  It hangs on the room's picture, so both stay together in any window. Only in a narrow one it moves to the left
  (`guitar_aside`).
- The instrument on the wall is the one the player isn't holding. Only that patch of the board's picture is swapped:
  `wallPatch` in `room/stations.h`, `native/wall.png`, `sh room/build.sh wall`. Render it again when the wall or its light changes.

## What every playing screen shares

It is all in `stage.blood`, so a new playing screen starts from there.

- **The way back** is the first thing on the board, with the part of the day beside it (`stage_back`). While a song plays it says
  "← pause". Rhythm has no board while it plays, so there it is on the note with the strum's name.
- **The corner** at the top right (`stage_corner`) has the listening slip with the options, and at most one slip below it that helps here.
  The options show only what works on that screen. Esc closes them before it goes back (`App.or_close`).
- **The bottom row** (`stage_foot`, or `at_the_neck` with a hand on the neck): words on the left, ways on at the right, the golden one last.
  When a strip of music takes the bottom, the way on is in the corner.
- The middle is each screen's own. Two panels for a change and the close view of the strings for Rhythm stay as they are.

## Looking at one

    sh tools/look.sh build/look jam recordings

takes each by day, at sunset, at night and in a small window. `--near 0.5` stops the eye halfway, to look at the walk:

    build/Blunder.app/Contents/MacOS/blunder --pretend --open jam --near 0.5

To judge how a walk moves, film it: `sh tools/film.sh <folder> songs|jam|recordings|tune` saves every sixtieth of a second,
there and back. Look at the frames on both sides of the cut: there must never be words from one place over the other.
