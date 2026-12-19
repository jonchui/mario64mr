/* A side course's level: read from a text file, and made into its mesh and collision. Plain C, none of the game's
 * headers: the game uses it (unity_course.inc.h), and so do its tests and the 3D viewer (course_view.py).
 *
 * A character of the file is a cell COURSE_CELL game units across and high:
 *   #  earth, grass on top      =  a plank, at the cell's top      .  nothing
 *   o  a coin                   g  an enemy (the game's Goomba)
 *   S  the pipe in              F  the finish flag                 E  the pipe out
 * A line starting with ';' is a comment; a blank line starts the next section, to the right of the one before, at most
 * COURSE_SECTION_WIDTH wide. Each section's checkpoint is the ground in its third column, or nearest to it. */
#ifndef COURSE_LEVEL_H
#define COURSE_LEVEL_H

#define COURSE_CELL 150
#define COURSE_HALF_DEPTH 150
#define COURSE_SECTION_WIDTH 20
#define COURSE_SECTIONS_MOST 5 /* (a level is 16384 units across) */
#define COURSE_COLUMNS_MOST (COURSE_SECTION_WIDTH * COURSE_SECTIONS_MOST)
#define COURSE_ROWS_MOST 24
#define COURSE_QUADS_MOST 8000
#define COURSE_SOLIDS_MOST 700 /* (what the game's pool of surfaces holds, with room for the objects') */
#define COURSE_ERROR_MOST 160

struct CourseLevel {
    char cells[COURSE_ROWS_MOST][COURSE_COLUMNS_MOST]; /* (the lowest row first) */
    int width, height;
    int finish_x;
    int checkpoint_count;
    short checkpoints[COURSE_SECTIONS_MOST][2];
    char error[COURSE_ERROR_MOST]; /* ("" if it can be played) */
};

struct CourseQuad {
    short at[4][3];
    unsigned char color[4][3];
};

struct CourseMesh {
    struct CourseQuad quads[COURSE_QUADS_MOST];
    int quad_count;
    short solids[COURSE_SOLIDS_MOST][4][3];
    int solid_count;
};

/* Reads a level; 0 if it can't be played, with `level->error` saying why */
int course_level_parse(const char *text, struct CourseLevel *level);
/* Makes its mesh and collision; 0 if it has too much in it, as above */
int course_level_build(struct CourseLevel *level, struct CourseMesh *mesh);
/* Finds its pipes, finish and checkpoints, as after its cells are changed (course_edit.c); 0 if it can't be played */
int course_level_find_places(struct CourseLevel *level);
/* The left side of a column, game units: the course is centred on the level's middle */
int course_level_x(const struct CourseLevel *level, int column);

/* Opens the level to play: one of the .txt files in `folder`, in order of name, then the one built in. It is one that's
 * new or changed since the last time, else the one after the last if `advance`, else the last again. Files are read
 * each time. One that can't be played is written of in the folder's errors.log, and the built-in one opened instead.
 * Returns its number from 1; `*failed` says whether a file couldn't be played. */
int course_level_open(const char *folder, int advance, struct CourseLevel *level, struct CourseMesh *mesh, int *failed);

/* Saves the level last opened, as it's been built on since: in its own file if that's a my-level-<n>.txt, else in a
 * new one of those, which then is the one last opened. 0 if it can't be written */
int course_level_save(const char *folder, const struct CourseLevel *level);
#endif
