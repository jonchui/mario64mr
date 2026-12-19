/* Edits to a side course's level by hand (course_edit.h) */
#include "course_edit.h"

#include <stdlib.h>
#include <string.h>

#define NOTHING '.'

static int is_fixed(char kind) { return kind == 'S' || kind == 'E' || kind == 'F'; }
static int is_thing(char kind) { return kind == 'o' || kind == 'g'; }

static int in_level(const struct CourseEdit *edit, int column, int row) {
    return column >= 0 && column < edit->level->width && row >= 0 && row < COURSE_ROWS_MOST;
}

static int things_in(const struct CourseLevel *level) {
    int things = 0;
    for (int row = 0; row < level->height; row++) {
        for (int column = 0; column < level->width; column++) things += is_thing(level->cells[row][column]);
    }
    return things;
}

/* The level made again as `cells`, if it can be; else left as it is. 1 if it changed */
static int make(struct CourseEdit *edit, CourseCells cells) {
    static CourseCells was;
    struct CourseLevel *level = edit->level;
    if (memcmp(level->cells, cells, sizeof(was)) == 0) return 0;
    int things_before = things_in(level);
    memcpy(was, level->cells, sizeof(was));
    memcpy(level->cells, cells, sizeof(was));
    int things = things_in(level);
    /* (a file's own level can have more: then fewer is fine) */
    int held = things <= COURSE_EDIT_THINGS_MOST || things <= things_before;
    if (held && course_level_find_places(level) && course_level_build(level, edit->mesh)) return 1;
    memcpy(level->cells, was, sizeof(was));
    course_level_find_places(level);
    course_level_build(level, edit->mesh);
    return 0;
}

/* The level with one cell changed, by the brush: it covers nothing, and rubs out nothing fixed */
static int paint_cell(struct CourseEdit *edit, int column, int row) {
    static CourseCells cells;
    char there = edit->level->cells[row][column];
    if (edit->piece == COURSE_EDIT_ERASER ? is_fixed(there) : there != NOTHING) return 0;
    memcpy(cells, edit->level->cells, sizeof(cells));
    cells[row][column] = edit->piece;
    return make(edit, cells);
}

/* Every cell from where the stroke was to here */
static int paint_to(struct CourseEdit *edit, int column, int row) {
    int from_column = edit->column, from_row = edit->row, changed = 0;
    int across = column - from_column, up = row - from_row;
    int steps = abs(across) > abs(up) ? abs(across) : abs(up);
    for (int i = 1; i <= steps; i++) {
        /* (rounded to the nearest cell, either way) */
        int at_column = from_column + (2 * across * i + (across < 0 ? -steps : steps)) / (2 * steps);
        int at_row = from_row + (2 * up * i + (up < 0 ? -steps : steps)) / (2 * steps);
        changed |= paint_cell(edit, at_column, at_row);
    }
    return changed;
}

/* The piece carried, at a cell: the level as it was, with it there */
static int carry_to(struct CourseEdit *edit, int column, int row) {
    static CourseCells cells;
    if (is_fixed(edit->without[row][column])) return 0;
    memcpy(cells, edit->without, sizeof(cells));
    cells[row][column] = edit->piece;
    return make(edit, cells);
}

static int carry_outside(struct CourseEdit *edit) {
    if (is_fixed(edit->piece)) return 0;
    return make(edit, edit->without);
}

static void begin_stroke(struct CourseEdit *edit, enum CourseStroke stroke, char piece) {
    edit->stroke = stroke;
    edit->piece = piece;
    edit->column = edit->row = -1;
    memcpy(edit->before, edit->level->cells, sizeof(edit->before));
    memcpy(edit->without, edit->level->cells, sizeof(edit->without));
}

void course_edit_begin(struct CourseEdit *edit, struct CourseLevel *level, struct CourseMesh *mesh) {
    memset(edit, 0, sizeof(*edit));
    edit->level = level;
    edit->mesh = mesh;
    level->height = COURSE_ROWS_MOST;
}

int course_edit_press(struct CourseEdit *edit, char brush, int column, int row) {
    if (edit->stroke != COURSE_STROKE_NONE || !in_level(edit, column, row)) return 0;
    char there = edit->level->cells[row][column];
    if (there != NOTHING && brush != COURSE_EDIT_ERASER) {
        begin_stroke(edit, COURSE_STROKE_CARRY, there);
        edit->without[row][column] = NOTHING;
        return 1;
    }
    if (brush == COURSE_EDIT_NO_BRUSH) return 0;
    begin_stroke(edit, COURSE_STROKE_PAINT, brush);
    course_edit_drag(edit, 1, column, row);
    return 1;
}

void course_edit_take(struct CourseEdit *edit, char piece) {
    if (edit->stroke == COURSE_STROKE_NONE) begin_stroke(edit, COURSE_STROKE_CARRY, piece);
}

int course_edit_drag(struct CourseEdit *edit, int inside, int column, int row) {
    if (edit->stroke == COURSE_STROKE_NONE) return 0;
    if (!inside || !in_level(edit, column, row)) {
        edit->column = -1;
        return edit->stroke == COURSE_STROKE_CARRY ? carry_outside(edit) : 0;
    }
    if (edit->column == column && edit->row == row) return 0;
    int changed;
    if (edit->stroke == COURSE_STROKE_CARRY) changed = carry_to(edit, column, row);
    else if (edit->column < 0) changed = paint_cell(edit, column, row);
    else changed = paint_to(edit, column, row);
    edit->column = column;
    edit->row = row;
    return changed;
}

int course_edit_release(struct CourseEdit *edit) {
    if (edit->stroke == COURSE_STROKE_NONE) return 0;
    edit->stroke = COURSE_STROKE_NONE;
    if (memcmp(edit->before, edit->level->cells, sizeof(edit->before)) == 0) return 0;
    if (edit->undo_count == COURSE_EDIT_UNDO_MOST) {
        memmove(edit->undo[0], edit->undo[1], sizeof(CourseCells) * (COURSE_EDIT_UNDO_MOST - 1));
        edit->undo_count--;
    }
    memcpy(edit->undo[edit->undo_count++], edit->before, sizeof(edit->before));
    return 1;
}

int course_edit_undo(struct CourseEdit *edit) {
    if (edit->stroke != COURSE_STROKE_NONE || edit->undo_count == 0) return 0;
    return make(edit, edit->undo[--edit->undo_count]);
}
