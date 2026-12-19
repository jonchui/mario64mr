# Side-course levels

On Vision Pro you can build one by hand: in a diorama, open the treasure chest. It's saved as `my-level-1.txt` (2, 3…) in
the folder below, and a file you wrote yourself is never changed. How it works: [docs/build-mode.md](../../../docs/build-mode.md).

A level is a text file. Put it in the game's `sm64/courses` folder and go in the pipe nearer the castle.

```
; a comment
..........ooo
.S..............F..E
####################
```

| | | | |
|---|---|---|---|
| `#` earth | `=` plank | `o` coin | `g` Goomba |
| `S` pipe in | `F` flag | `E` pipe out | `.` nothing |

- One each of `S`, `F` and `E`. A blank line starts the next section, to the right.
- At most 5 sections, each up to 20 wide and 24 high. Each section's checkpoint is the ground in its third
  column, or nearest to it.
- Files are played in order of name, then Ridgeway. Clear one and go in again for the next. A new or changed file comes
  first, with no restart. If one can't be played, Ridgeway is, and `courses/errors.log` says why.

See one in 3D first, or why it can't be played: `python3 native/fullgame/course_view.py level.txt`

Onto the headset:

- **Quest**: `adb push level.txt /sdcard/Android/data/com.lucasmartinic.mario64mr/files/sm64/courses/`
- **Vision Pro**: in the Files app, On My Apple Vision Pro › Mario 64 MR › sm64 › courses
