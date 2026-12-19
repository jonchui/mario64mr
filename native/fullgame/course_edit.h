/* Edits to a side course's level by hand (docs/build-mode.md): pieces picked up, put down, laid in a row and rubbed
 * out, on its cells. Plain C, none of the game's headers (unity_build.inc.h uses it).
 *
 * - An edit is a stroke: pressed at a cell, dragged over others, released. The level and its mesh are made again at each
 *   cell, so a piece carried shows where it would go.
 * - The pipes and the flag are fixed pieces: moved, but never removed or covered.
 * - An edit that would leave a level that can't be played, or with more in it than the game holds, isn't made. */
#ifndef COURSE_EDIT_H
#define COURSE_EDIT_H
#include "course_level.h"

#define COURSE_EDIT_UNDO_MOST 32
#define COURSE_EDIT_THINGS_MOST 120 /* (coins and enemies: the game's 240 objects hold these, and everything else) */
#define COURSE_EDIT_NO_BRUSH 0
#define COURSE_EDIT_ERASER '.'

typedef char CourseCells[COURSE_ROWS_MOST][COURSE_COLUMNS_MOST];

enum CourseStroke { COURSE_STROKE_NONE, COURSE_STROKE_PAINT, COURSE_STROKE_CARRY };

struct CourseEdit {
    struct CourseLevel *level;
    struct CourseMesh *mesh;
    enum CourseStroke stroke;
    char piece;              /* (the brush, or the piece carried) */
    int column, row;         /* (where the stroke last was in the level) */
    CourseCells before;      /* (the level as the stroke began) */
    CourseCells without;     /* (...without the piece carried) */
    CourseCells undo[COURSE_EDIT_UNDO_MOST];
    int undo_count;
};

/* Begins on a level that can be played, its rows all there to build in */
void course_edit_begin(struct CourseEdit *edit, struct CourseLevel *level, struct CourseMesh *mesh);
/* A stroke begins at a cell: what's there is picked up (the eraser: rubbed out), or with nothing there the brush's piece
 * put down. 0 if there's nothing to do there with that brush */
int course_edit_press(struct CourseEdit *edit, char brush, int column, int row);
/* A stroke begins with a new piece in the hand, not in the level yet */
void course_edit_take(struct CourseEdit *edit, char piece);
/* The stroke goes on to a cell, or outside the level (inside 0). 1 if the level changed */
int course_edit_drag(struct CourseEdit *edit, int inside, int column, int row);
/* The stroke ends. 1 if it changed the level: there's something to undo, and to save */
int course_edit_release(struct CourseEdit *edit);
/* Back to before the last stroke. 1 if there was one */
int course_edit_undo(struct CourseEdit *edit);
#endif
