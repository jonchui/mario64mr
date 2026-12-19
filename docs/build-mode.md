# Build mode

**Why**: place blocks, coins and enemies by hand in the 2D side course, then play it at once. Mario Maker on a table.

## How it works for the player

In the side course, as a diorama, opening the treasure chest starts building and closing it plays.

- Building, the level holds still, Mario with it, and the diorama zooms in far enough to pinch a block.
- The chest holds tools instead of its usual things: earth, plank, coin, Goomba, eraser, undo.
- Pinch a piece's tile to take one in the hand; let go of it in the level.
- Touch a tile (or look at it and pinch) to make it the brush, lit gold. Pinch in an empty part of the level and drag to
  lay a row. Touch it again for no brush.
- Pinch something already there to move it. Let go of it outside the level and it's gone. The pipes and the flag can
  be moved, never removed.
- A pinch anywhere else still moves, turns and zooms the diorama.
- Closing the chest puts everything back where it was built, and Mario down where he was (or at the start, with no
  ground there).

## Rules

- A level stays one that can be played: an edit the game can't hold (too many blocks or things) isn't made.
- Each finished edit is saved, as `courses/my-level-1.txt` (2, 3…). A level file you wrote yourself, or Ridgeway, is
  never written over: building on it makes a new one.
- Undo goes back up to 32 edits, since the chest was opened.

## Approaches

1. **Edit the level's grid, and make the level again from it** (picked): the same reader, mesh and collision as a level
   file's, so what's built is what's played, and saving is writing the text.
2. Place free objects, as the chest's: no grid, but nothing to stand on lines up, and it needs a file format of its own.
3. Full 3D blocks, in any level: needs new collision, drawing and saving. Later, if this is fun.

## Parts

- `native/fullgame/course_edit.c`: the edits, on a level's cells. Plain C.
- `native/fullgame/unity_build.inc.h`: the level made again as it's edited, held still, saved, and played.
- `LevelBuilder.swift`: the grid in the room, and the hand's strokes, for the game.
- `TreasureChest.swift`: the tools. `Diorama.swift`: which pinches are the builder's.

## Not yet

A new empty level, a wider choice of pieces, the window (only dioramas), the Quest's hands (its app isn't in this
repository; it plays the files).
