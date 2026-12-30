# How the room sounds

Two things sound besides the player and what Blunder plays for them: what a hand touches, and the club next door.

## The idea

Blunder's motto is "Play, get it wrong, play it again." So the music isn't a track. It is a club rehearsing on the other
side of the wall: they play a tune through, somebody goes over a part alone, loses it and starts again, and then nobody
plays for ten or fifteen seconds. The wall keeps it soft.

It is one rehearsal for the whole room. Going to another place never starts it again; it moves who is heard best:

| Place | Who is near |
| --- | --- |
| Board | everybody as they play at that hour |
| Songs | everybody, and the door is open |
| A song's own page | bass and brushes; the tune steps back for the player's song |
| Chords | the guitar |
| Rhythm, before it starts | brushes and bass |
| The amp, before it starts | brushes, bass and piano, and hardly any guitar |
| Diary | the piano |
| Recordings | the whole club, a room further away |

## Rules

- **The player comes first.** The club plays only while a page is at rest (`App.at_rest`), and never where Blunder listens
  for good or bad: tuner, chord lessons, changes, reading, the guitar test, and anything that is running. When the player
  strums it stops in 0.3 seconds, and the strum that stopped it is judged like any other. It comes back only when the
  player is done there. In the menus Blunder doesn't listen, so playing doesn't stop it.
- **Answer at once.** Nobody waits for the next bar to turn a page. The touch is heard immediately, and the music moves
  within about a second.
- **A sound comes from the thing, not from the button.** Chalk on the board, paper on the table, metal on the amp.
- **Nothing sounds under the pointer, for a mistake, or for what moves by itself.** `App.moved` is heard only right after a
  press. Whatever starts music, listening or a recording makes no sound of its own.
- **The more often it is heard, the shorter and quieter it is.** Never the same twice, and softer each time in a row.
- **In and out are the same thing, moved the other way.** In, on and up are a little higher; back, off and down a little
  lower and softer (`App.leaning`).
- **Everything can be turned off.** "music on" is on the board. Touches follow "Play user interface sound effects" in
  System Settings.
- **No track, no loop, no generated tune.** Tunes are written by hand around one idea. Chance decides who plays, where
  somebody stops, and how steady the hands are. It never picks a note of the tune.

## Where things are

| What | Where |
| --- | --- |
| What a thing sounds like when touched | `contact.blood` |
| Which press touches what, and when it is heard | `hands.blood` |
| The tunes, in the player's own song format | `club_tunes.blood` |
| From a score to notes in time: phrases, the slowing end, loose hands | `perform.blood` |
| The instruments, the echo and the wall | `players.blood` |
| Who plays what at which hour, the silences, and when the club may play | `club.blood` |
| The queues to the speaker: Blunder's own playing, the club, touches | `native/audio_mac.m` |

The club has its own queue of 0.45 seconds, so a slow frame is never heard. Touches have no queue, so they are never late.

## Adding something

- **A thing to touch**: a line in `Touch`, its tones and what the hand does in `Touch.sound`, its loudness in `Touch.peak`,
  and the press in `App.touched`. The compiler asks for the rest.
- **Who is near where**: `App.near` in `club.blood`. Above 1 calls somebody forward who only plays along as a guest.
- **A tune**: a song in `club_tunes.blood` with sections `A`, `A2`, `B` and `End`, and a line in `club_tunes`. The tests
  count its beats and look for notes that rub against their chord.
- **An hour or another line-up**: `rehearsal` in `club.blood`.
- **Too loud or too quiet**: `CLUB_GAIN` in `players.blood`, `Touch.peak` in `contact.blood`.

    build/Blunder.app/Contents/MacOS/blunder --sounds build/sounds

saves every touch four times, a rehearsal at each hour, and a walk through the room (`walk.wav`) as WAV files, to hear them
without the app.

## The club and the microphone

The microphone is open only where something is played (`App.listens`). It hears the club too. Blunder knows what it sent to the speaker, learns how much of that comes back
(`Club.outplayed`), again each time the microphone is opened, and takes only what is clearly louder for the player. With the music about as loud as the guitar, a
soft strum can't be told from it.

## Where this comes from

- Contact sounds: van den Doel, Kry and Pai, [FoleyAutomatic](https://www.cs.mcgill.ca/~kry/pubs/foleyautomatic/foleyautomatic.pdf) (2001).
  Things ring in their own tones, the length of a touch says how hard it is, and a rub gets higher and louder with speed.
- Paper: Houle and Sethna, [Acoustic emission from crumpling paper](https://arxiv.org/abs/cond-mat/9512055) (1996). Many tiny
  buckles and a few loud ones.
- Playing like people: Bresin and Friberg, [Emotional coloring of computer-controlled music performances](https://continuum-hypothesis.com/music/FULLTEXT01.pdf),
  and Friberg's [rule system](https://www.speech.kth.se/music/publications/thesisaf/sammfa2nd.htm). The amounts are ours.
- One piece with a layer for each menu, that goes on while the player moves: Winifred Phillips on
  [LittleBigPlanet 3](https://gamedeveloper.com/audio/interactive-game-music-of-littlebigplanet-3-concepts-from-the-gdc-talk-). Elliot Callighan
  describes the same in [Mario Kart Wii](https://www.gamedeveloper.com/game-platforms/adaptive-audio-in-menus-game-development-s-untapped-opportunity).
- Not waiting for the bar: [Rhythm Quest](https://rhythmquestgame.com/devlog/08.html) tried it, and it felt slow.
- Same tune, other instruments by the hour, few of them, and silence: [on Animal Crossing's music](https://gameplay.co/animal-crossing-music-new-horizons-scruffy-youtube/).
- Repeating with a purpose is what generated music lacks: Dai and others, [What is missing in deep music generation?](https://arxiv.org/abs/2209.00182)
- Short, rare and quiet: Material's [guide to sound](https://m2.material.io/design/sound/applying-sound-to-ui.html).
