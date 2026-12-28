# Writing and drawing on a material

Every material carries words or drawings. `page.blood` is the one way to put them there, for every screen and every
material. A screen says **what** is written or drawn, **where** and **how big**. It never deals with bending, ink on paper,
missing letters, lines that are too long, how many shapes a canvas holds, or what a screen reader is told.

```
sheet(mut v, "note", 0, Sheet { w: 236.0, h: 180.0, g, seed: 7, lean: -1.1 }, .None) { mut v, p =>
    let _ = p.write(mut v, "title", "Songs", 18.0, 48.0, 200.0, 41.0, .Marker, c_ink())
    p.press(mut v, "add", "Add a song", 18.0, 127.0, 17.5, .Marker, c_ink(), false, .AddSongs)
    p.draw(mut v, "staff") { mut m => m.line(18.0, 90.0, 218.0, 90.0, 1.0, c_ink_dim()) }
}
```

- **Sheet**: `stock` is `.Cut`, `.Card(dye)` (coloured card; `.Gold` is the way on), `.Torn`, `.Leaf(side)` (a page of a bound book), `.Board` (the greenboard) or `.Bare` (a flat thing already in the picture, such as a cassette's label).
  `seed` keeps a thing on its own piece of paper. Give a message and the whole sheet can be picked up.
- **Words**: `write`, `write_mid`, `write_all` (over several lines), `press`, `press_mid`, `tag` (in highlighter).
  Hands are `.Marker`, `.Pencil`, `.Chalk` and `.Print`. Lyrics are in `.Print`, which knows any alphabet.
- **Drawings**: `draw` with `line`, `bow`, `dot`, `ring`, `arrow`, `star`; `under` (a pen line below words), `stroke` (a strum sign);
  and `chord` for a whole chord diagram. `wash` is a broad marker behind something, `punched` the holes of a notebook page, `tape` a strip of tape, and `hang` one short piece over the top edge.
- **Rows that scroll**: `written` and `written_btn`, on paper with no lean and little bend.

Places and sizes are in points at scale 1. Text sizes are those of an ordinary font.

## Small notes

A note in the picture is said row by row, and `note.blood` cuts the paper to fit. Nothing on it needs a place or a size.

```
note(mut v, "slip", 0.0, 0.5) { mut n =>
    n.line("I hear Em", 16.0, .Marker, c_ink_green())
    n.beside()
    n.level(lit)
    n.beside()
    n.press("options", 16.0, .ToggleOptions)
}
```

- `line` wraps when it has a row to itself. `beside` puts the next thing on the same row, and `gap` pushes it to the right.
- Also `draw`, `level`, `stars`, `chord`, `cell` (columns), `choice` (a column to press), and `pick`, which makes the whole last row something to press.
- `Page.rows` puts the same rows on any page, for example the tools under the songbook. Several `gap`s share the room.
- `paper_btn` is a slip to press. The gold one is the way on, and there is never more than one.
- Paper is almost flat at rest and only bends as it is picked up. How flat is one number, `AT_REST` in `page.blood`; card is stiff already.
- Paper that hangs gets tape: `n.hang()` on a note, `p.hang(mut v, seed)` on a sheet. A torn strip has a piece at each end.
  What lies on the table, what is there to be pressed, and a note close under another one have none. How tape looks is in `tape.blood`.
- What you read while you play is at least 27 points. Remarks are in pencil.

**A new material** is one more `Stock` and its line in `sheet`. It paints itself and returns the `WritingSurface` that says
where a point on it lands. Every word and drawing then works on it.

**A better pen** (letters, wrapping, screen reading) is a change in `page.blood` only. Today a line whose letters the pen
doesn't all know is set in type, whole, and the words are also there as text that can't be seen, for screen readers.

A sheet and what is on it are painted again only when they change. So lifting under the pointer goes in a few steps, and
something that moves all the time, like the line in Rhythm or the pick over a song, is drawn in a canvas of its own with `Page.at`.

The guitar lies over the words and takes only the presses that land on its strings, so a note may reach into its box.

Nothing is left on the older paper. The songbook's binding, page edges and shade are in `book_paper.blood`,
and the staves of a tune in `song_notes.blood`.
