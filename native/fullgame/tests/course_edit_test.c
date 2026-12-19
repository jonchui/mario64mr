/* Tests of building a side course's level (course_edit.c), and of saving it, without the game. Run by
 * course_level_test.py: course_edit_test <an empty folder> */
#include <stdio.h>
#include <string.h>
#include "course_edit.h"

#define LEVEL ".S..o...F.E.\n############\n"
#define GROUND_ROW 0
#define STAND_ROW 1

static int failures;
static struct CourseLevel level;
static struct CourseMesh mesh;
static struct CourseEdit edit;

static void check(int good, const char *what) {
    printf("  %s %s\n", good ? "ok  " : "FAIL", what);
    failures += !good;
}

static void begin(void) {
    course_level_parse(LEVEL, &level);
    course_level_build(&level, &mesh);
    course_edit_begin(&edit, &level, &mesh);
}

static char at(int column, int row) { return level.cells[row][column]; }

static int count(char kind) {
    int found = 0;
    for (int row = 0; row < COURSE_ROWS_MOST; row++) {
        for (int column = 0; column < COURSE_COLUMNS_MOST; column++) found += level.cells[row][column] == kind;
    }
    return found;
}

static void test_taking(void) {
    begin();
    int solids = mesh.solid_count;
    course_edit_take(&edit, '#');
    check(!course_edit_drag(&edit, 0, 0, 0) && count('#') == 12, "a new block in the hand isn't in the level");
    check(course_edit_drag(&edit, 1, 5, 4) && at(5, 4) == '#', "over the level, it shows where it would go");
    check(mesh.solid_count == solids + 4, "with its collision");
    course_edit_drag(&edit, 1, 6, 4);
    check(at(5, 4) == '.' && at(6, 4) == '#', "and goes with the hand");
    check(course_edit_release(&edit) && at(6, 4) == '#', "let go of, it stays");
    course_edit_take(&edit, 'g');
    course_edit_drag(&edit, 1, 6, 5);
    course_edit_drag(&edit, 0, 0, 0);
    check(!course_edit_release(&edit) && count('g') == 0, "let go of outside, there's none");
}

static void test_moving(void) {
    begin();
    check(course_edit_press(&edit, COURSE_EDIT_NO_BRUSH, 4, STAND_ROW), "a coin is picked up");
    course_edit_drag(&edit, 1, 5, 3);
    course_edit_release(&edit);
    check(at(4, STAND_ROW) == '.' && at(5, 3) == 'o', "and moved");
    course_edit_press(&edit, '#', 5, 3);
    course_edit_drag(&edit, 1, 6, GROUND_ROW);
    course_edit_drag(&edit, 1, 7, 3);
    course_edit_release(&edit);
    check(at(6, GROUND_ROW) == '#' && at(7, 3) == 'o', "carried over the ground, it leaves it there");
    course_edit_press(&edit, COURSE_EDIT_NO_BRUSH, 7, 3);
    course_edit_drag(&edit, 0, 0, 0);
    check(course_edit_release(&edit) && count('o') == 0, "let go of outside, it's gone");
    check(!course_edit_press(&edit, COURSE_EDIT_NO_BRUSH, 7, 3), "nothing there and no brush: nothing to do");
}

static void test_fixed_pieces(void) {
    begin();
    short finish = level.finish_x;
    course_edit_press(&edit, COURSE_EDIT_NO_BRUSH, 8, STAND_ROW);
    course_edit_drag(&edit, 1, 7, STAND_ROW);
    course_edit_release(&edit);
    check(at(7, STAND_ROW) == 'F' && level.finish_x == finish - COURSE_CELL, "the flag moves, and the finish with it");
    course_edit_press(&edit, COURSE_EDIT_NO_BRUSH, 7, STAND_ROW);
    course_edit_drag(&edit, 0, 0, 0);
    course_edit_release(&edit);
    check(count('F') == 1, "it's never lost outside");
    course_edit_press(&edit, COURSE_EDIT_ERASER, 1, STAND_ROW);
    course_edit_release(&edit);
    check(count('S') == 1, "the eraser leaves the pipe in");
    course_edit_take(&edit, '#');
    course_edit_drag(&edit, 1, 1, STAND_ROW);
    course_edit_release(&edit);
    check(count('S') == 1, "and nothing is put down over it");
}

static void test_painting(void) {
    begin();
    check(course_edit_press(&edit, '=', 2, 4), "a brush puts one down where there's nothing");
    course_edit_drag(&edit, 1, 7, 4);
    course_edit_release(&edit);
    check(count('=') == 6, "a fast hand leaves no gaps");
    course_edit_press(&edit, '#', 4, 5);
    course_edit_drag(&edit, 1, 4, 3);
    course_edit_release(&edit);
    check(at(4, 4) == '=' && at(4, 3) == '#', "it covers nothing that's there");
    check(course_edit_undo(&edit) && at(4, 3) == '.' && at(4, 5) == '.' && count('=') == 6, "undo takes back the whole stroke");
    course_edit_press(&edit, COURSE_EDIT_ERASER, 2, 4);
    course_edit_drag(&edit, 0, 0, 0);
    course_edit_drag(&edit, 1, 7, 4);
    course_edit_release(&edit);
    check(count('=') == 4, "out of the level and in again, it carries on from where it came in");
    course_edit_undo(&edit);
    course_edit_undo(&edit);
    check(count('=') == 0 && !course_edit_undo(&edit), "back to the start, there's no more to undo");
}

/* How light the soil's front is at the foot of a column */
static int soil_at_foot(int column) {
    int x = course_level_x(&level, column);
    for (int i = 0; i < mesh.quad_count; i++) {
        const struct CourseQuad *quad = &mesh.quads[i];
        int low = 0, front = 1, across = 1;
        for (int k = 0; k < 4; k++) {
            front = front && quad->at[k][2] == COURSE_HALF_DEPTH;
            across = across && quad->at[k][0] >= x && quad->at[k][0] <= x + COURSE_CELL;
            if (quad->at[k][1] == 0) low = quad->color[k][0];
        }
        if (front && across && low) return low;
    }
    return 0;
}

static void test_looks(void) {
    begin();
    int light = soil_at_foot(5);
    course_edit_take(&edit, '#');
    course_edit_drag(&edit, 1, 5, 8);
    course_edit_release(&edit);
    check(light > 0 && soil_at_foot(5) == light, "a block in the air leaves the ground under it as light as it was");
}

static void test_limits(void) {
    begin();
    for (int row = 2; row < COURSE_ROWS_MOST; row += 2) {
        course_edit_press(&edit, 'o', 0, row);
        course_edit_drag(&edit, 1, 19, row);
        course_edit_release(&edit);
    }
    check(count('o') == COURSE_EDIT_THINGS_MOST, "no more coins than the game holds");
    begin();
    for (int row = 0; row < COURSE_ROWS_MOST; row += 2) {
        for (int column = 0; column < 20; column += 2) {
            for (int k = 0; k < 2; k++) {
                course_edit_take(&edit, '=');
                course_edit_drag(&edit, 1, column, row + k);
                course_edit_release(&edit);
            }
        }
    }
    check(mesh.solid_count <= COURSE_SOLIDS_MOST && level.error[0] == 0, "nor more ground");
    begin();
    course_edit_press(&edit, COURSE_EDIT_ERASER, 0, GROUND_ROW);
    course_edit_drag(&edit, 1, 19, GROUND_ROW);
    course_edit_release(&edit);
    check(count('#') == 0 && level.checkpoint_count == 1, "with no ground left there's still a place to start");
    check(level.checkpoints[0][0] == course_level_x(&level, 1) + COURSE_CELL / 2, "the pipe in");
}

static int same_cells(const struct CourseLevel *a, const struct CourseLevel *b) {
    return a->width == b->width && memcmp(a->cells, b->cells, sizeof(a->cells)) == 0;
}

static int exists(const char *folder, const char *name) {
    char path[1200];
    snprintf(path, sizeof(path), "%s/%s", folder, name);
    FILE *file = fopen(path, "r");
    if (file) fclose(file);
    return file != NULL;
}

static void put_file(const char *folder, const char *name) {
    char path[1200];
    snprintf(path, sizeof(path), "%s/%s", folder, name);
    FILE *file = fopen(path, "w");
    if (!file) return;
    fputs("; mine\n" LEVEL, file);
    fclose(file);
}

static void build_one(int column) {
    course_edit_begin(&edit, &level, &mesh);
    course_edit_take(&edit, '#');
    course_edit_drag(&edit, 1, column, 6);
    course_edit_release(&edit);
}

static void test_saving(const char *home) {
    static struct CourseLevel built;
    char folder[1100];
    int failed, number;
    snprintf(folder, sizeof(folder), "%s/courses", home); /* (not there yet) */
    course_level_open(folder, 0, &level, &mesh, &failed);
    build_one(45);
    check(course_level_save(folder, &level) && exists(folder, "my-level-1.txt"), "Ridgeway, built on, is a level of its own");
    built = level;
    number = course_level_open(folder, 0, &level, &mesh, &failed);
    check(number == 1 && !failed && same_cells(&built, &level), "opened again, it's as it was built");
    build_one(50);
    check(course_level_save(folder, &level) && !exists(folder, "my-level-2.txt"), "built on again, it's saved in its place");
    built = level;
    course_level_open(folder, 0, &level, &mesh, &failed);
    check(same_cells(&built, &level), "with both changes");
    check(course_level_open(folder, 1, &level, &mesh, &failed) == 2, "cleared, Ridgeway is next: not the same file as new");

    put_file(folder, "a.txt");
    check(course_level_open(folder, 0, &level, &mesh, &failed) == 1 && level.width == 20, "a file of the player's own");
    build_one(5);
    check(course_level_save(folder, &level) && exists(folder, "my-level-2.txt"), "built on, is saved as another");
    course_level_open(folder, 0, &level, &mesh, &failed);
    check(level.cells[6][5] == '#', "which is the one opened next");
}

int main(int argc, char **argv) {
    if (argc < 2) return 2;
    test_taking();
    test_moving();
    test_fixed_pieces();
    test_painting();
    test_looks();
    test_limits();
    test_saving(argv[1]);
    printf(failures ? "%d failed\n" : "all passed\n", failures);
    return failures != 0;
}
