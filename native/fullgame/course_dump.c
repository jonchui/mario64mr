/* A side course's level as JSON, for the 3D viewer (course_view.py): course_dump <level.txt> */
#include <stdio.h>
#include "course_level.h"

#define FILE_MOST 65536

int main(int argc, char **argv) {
    static char text[FILE_MOST + 1];
    static struct CourseLevel level;
    static struct CourseMesh mesh;
    FILE *file = argc > 1 ? fopen(argv[1], "rb") : NULL;
    if (!file) { fprintf(stderr, "usage: course_dump <level.txt>\n"); return 2; }
    text[fread(text, 1, FILE_MOST, file)] = 0;
    fclose(file);
    if (!course_level_parse(text, &level) || !course_level_build(&level, &mesh)) {
        fprintf(stderr, "%s: %s\n", argv[1], level.error);
        return 1;
    }
    printf("{\"left\":%d,\"width\":%d,\"finish\":%d,\"quads\":[", course_level_x(&level, 0), level.width * COURSE_CELL, level.finish_x);
    for (int i = 0; i < mesh.quad_count; i++) {
        for (int k = 0; k < 4; k++) {
            const short *at = mesh.quads[i].at[k];
            const unsigned char *color = mesh.quads[i].color[k];
            printf("%s%d,%d,%d,%d,%d,%d", i || k ? "," : "", at[0], at[1], at[2], color[0], color[1], color[2]);
        }
    }
    printf("],\"things\":[");
    int things = 0;
    for (int row = 0; row < level.height; row++) {
        for (int column = 0; column < level.width; column++) {
            char kind = level.cells[row][column];
            if (kind != 'o' && kind != 'g' && kind != 'S' && kind != 'E') continue;
            printf("%s[\"%c\",%d,%d]", things++ ? "," : "", kind, course_level_x(&level, column) + COURSE_CELL / 2, row * COURSE_CELL);
        }
    }
    printf("]}\n");
    return 0;
}
