/* Tests of a side course's level files (course_level.c), without the game. Run by course_level_test.py. */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "course_level.h"

#define ENDS ".S.F.E\n"
#define GROUND "######\n"

static int failures;
static struct CourseLevel level;
static struct CourseMesh mesh;

static void check(int good, const char *what) {
    printf("  %s %s\n", good ? "ok  " : "FAIL", what);
    failures += !good;
}

static void test_refusals(void) {
    static const struct { const char *name, *text, *why; } cases[] = {
        { "empty", "", "nothing" },
        { "only comments", "; a\n; b\n", "nothing" },
        { "an unknown character", "..?\n" ENDS GROUND, "line 1" },
        { "no finish", ".S...E\n" GROUND, "flag" },
        { "two pipes in", "S\n" ENDS GROUND, "pipe in" },
        { "no pipe out", ".S.F\n" GROUND, "pipe out" },
        { "too wide a section", ENDS GROUND "\n#####################\n", "over 20" },
        { "six sections", ENDS GROUND "\n####\n\n####\n\n####\n\n####\n\n####\n", "sections" },
    };
    for (int i = 0; i < (int) (sizeof(cases) / sizeof(cases[0])); i++) {
        int played = course_level_parse(cases[i].text, &level);
        check(!played && strstr(level.error, cases[i].why), cases[i].name);
    }
}

static void test_reading(void) {
    check(course_level_parse("; a comment\r\n" ".S.F.E\r\n######\r\n\r\n\r\n####\r\n", &level), "Windows line ends, and blank lines together");
    check(level.width == 40 && level.height == 2, "sections side by side");
    check(level.cells[0][20] == '#' && level.cells[1][20] == '.', "on the same ground");
    check(level.checkpoint_count == 2 && level.checkpoints[1][1] == COURSE_CELL, "a checkpoint for each");
    check(course_level_parse(ENDS "######", &level), "no line end after the last line");
}

static void test_checkpoints(void) {
    check(course_level_parse(ENDS GROUND "\n##.#\n", &level) && level.checkpoint_count == 2, "a section's third column over a gap");
    check(level.checkpoints[1][0] == course_level_x(&level, 23) + COURSE_CELL / 2, "its checkpoint is the ground nearest to it");
    check(course_level_parse(ENDS GROUND "\n..o\n\n###\n", &level) && level.checkpoint_count == 2, "a section with no ground has none");
    check(level.checkpoints[1][0] == course_level_x(&level, 42) + COURSE_CELL / 2, "the next section's comes after");
}

static void test_building(void) {
    course_level_parse(ENDS GROUND, &level);
    check(course_level_build(&level, &mesh), "built");
    check(mesh.solid_count == 6 + 6 + 2, "collision only on the sides that show");
    int upward = 0, inside = 1;
    for (int i = 0; i < mesh.solid_count; i++) {
        short (*p)[3] = mesh.solids[i];
        int along_x = p[1][0] - p[0][0], along_z = p[2][2] - p[1][2];
        upward += p[0][1] == COURSE_CELL && p[2][1] == COURSE_CELL && along_x > 0 && along_z < 0;
        for (int k = 0; k < 4; k++) inside = inside && p[k][0] > -8192 && p[k][0] < 8192;
    }
    check(upward == 6, "its ground faces up");
    check(inside, "inside the level");

    static char crowded[COURSE_SECTIONS_MOST * COURSE_ROWS_MOST * (COURSE_SECTION_WIDTH + 2)];
    char *end = crowded;
    for (int section = 0; section < COURSE_SECTIONS_MOST; section++) {
        for (int row = 0; row < COURSE_ROWS_MOST - 2; row++) end += sprintf(end, "%s\n", row % 2 ? "#.#.#.#.#.#.#.#.#.#." : ".#.#.#.#.#.#.#.#.#.#");
        end += sprintf(end, "%s####################\n\n", section ? "" : ENDS);
    }
    check(course_level_parse(crowded, &level) && !course_level_build(&level, &mesh) && strstr(level.error, "too much"),
          "more than the game can hold is refused");
}

int main(void) {
    test_refusals();
    test_reading();
    test_checkpoints();
    test_building();
    printf(failures ? "%d failed\n" : "all passed\n", failures);
    return failures != 0;
}
