/* A side course's level, from its text file to its mesh and collision (course_level.h) */
#include "course_level.h"

#include <dirent.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "course_builtin.inc.h" /* (course_builtin_text: course/ridgeway.txt, by patch_sm64ex.py or course_view.py) */

#define CHECKPOINT_COLUMN 2 /* (of each section: clear of the pipe in, in column 1) */
#define PLANK_THICKNESS 40
#define GRASS_OVERHANG 10
#define GRASS_THICKNESS 34
#define HILL_FOOT_Y -2600.f /* (below the view) */
#define HILLS 12
#define PINE_FIRST 3
#define PINE_EVERY 7
#define FULL_TURN 6.2831853f
#define FILE_MOST 65536
#define FILES_MOST 64
#define NAME_MOST 128
#define PATH_MOST 1400

#define EARTH '#'
#define PLANK '='
#define NOTHING '.'

struct Color { float r, g, b; };
struct Point { float x, y, z; };
struct Box { float x0, x1, y0, y1, z0, z1; };
enum Side { SIDE_TOP, SIDE_BOTTOM, SIDE_FRONT, SIDE_BACK, SIDE_LEFT, SIDE_RIGHT, SIDE_COUNT };

static const struct Color GRASS_LIGHT = { 112, 190, 84 }, GRASS_DARK = { 92, 170, 76 };
static const struct Color SOIL_TOP = { 176, 116, 74 }, SOIL_DEEP = { 104, 66, 58 };
static const struct Color WOOD = { 206, 152, 92 }, WOOD_DARK = { 138, 92, 60 };
static const struct Color PINE = { 48, 128, 98 }, TRUNK = { 110, 76, 56 };
static const struct Color HILL_NEAR = { 126, 172, 150 }, HILL_FAR = { 150, 182, 204 };
static const struct Color POLE = { 236, 236, 226 }, PENNANT = { 70, 110, 220 };

/* ---- Reading ---- */

static int refuse(struct CourseLevel *level, const char *why, int line) {
    if (line > 0) snprintf(level->error, sizeof(level->error), "line %d: %s", line, why);
    else snprintf(level->error, sizeof(level->error), "%s", why);
    return 0;
}

static char cell(const struct CourseLevel *level, int column, int row) {
    if (row < 0 || row >= level->height || column < 0 || column >= level->width) return NOTHING;
    return level->cells[row][column];
}

static int is_solid(char kind) { return kind == EARTH || kind == PLANK; }

/* The row of the highest solid cell in a column, or -1 over a gap */
static int ground_row(const struct CourseLevel *level, int column) {
    for (int row = level->height - 1; row >= 0; row--) {
        if (is_solid(cell(level, column, row))) return row;
    }
    return -1;
}

int course_level_x(const struct CourseLevel *level, int column) {
    return column * COURSE_CELL - level->width * COURSE_CELL / 2;
}

/* The column of the only cell of that kind; -1 if there's none, or more than one */
static int only_column(const struct CourseLevel *level, char kind) {
    int found = -1;
    for (int row = 0; row < level->height; row++) {
        for (int column = 0; column < level->width; column++) {
            if (level->cells[row][column] != kind) continue;
            if (found >= 0) return -1;
            found = column;
        }
    }
    return found;
}

struct Line { const char *text; int length, number; };

/* A section's lines, the lowest last, into the level's next columns */
static int add_section(struct CourseLevel *level, const struct Line *lines, int count) {
    if (level->width + COURSE_SECTION_WIDTH > COURSE_COLUMNS_MOST) {
        return refuse(level, "too many sections (5 at most)", lines[0].number);
    }
    for (int i = 0; i < count; i++) {
        char *row = &level->cells[count - 1 - i][level->width];
        if (lines[i].length > COURSE_SECTION_WIDTH) return refuse(level, "over 20 characters", lines[i].number);
        for (int c = 0; c < lines[i].length; c++) {
            if (!strchr("#=.ogSFE", lines[i].text[c])) return refuse(level, "a character it doesn't know", lines[i].number);
            row[c] = lines[i].text[c];
        }
    }
    level->width += COURSE_SECTION_WIDTH;
    if (count > level->height) level->height = count;
    return 1;
}

static void add_checkpoint(struct CourseLevel *level, int column, int row) {
    short *checkpoint = level->checkpoints[level->checkpoint_count++];
    checkpoint[0] = (short) (course_level_x(level, column) + COURSE_CELL / 2);
    checkpoint[1] = (short) (row * COURSE_CELL);
}

/* The column of a section with ground that's nearest its usual checkpoint; -1 if it has none */
static int checkpoint_column(const struct CourseLevel *level, int section) {
    for (int away = 0; away < COURSE_SECTION_WIDTH; away++) {
        int right = CHECKPOINT_COLUMN + away, left = CHECKPOINT_COLUMN - away;
        if (right < COURSE_SECTION_WIDTH && ground_row(level, section + right) >= 0) return section + right;
        if (left >= 0 && ground_row(level, section + left) >= 0) return section + left;
    }
    return -1;
}

/* The first section always has one, where Mario starts: with no ground in it, the pipe in */
static void find_checkpoints(struct CourseLevel *level) {
    level->checkpoint_count = 0;
    for (int section = 0; section < level->width; section += COURSE_SECTION_WIDTH) {
        int column = checkpoint_column(level, section);
        if (column >= 0) {
            add_checkpoint(level, column, ground_row(level, column) + 1);
        } else if (section == 0) {
            int row = 0;
            column = only_column(level, 'S');
            while (cell(level, column, row) != 'S') row++;
            add_checkpoint(level, column, row);
        }
    }
}

int course_level_find_places(struct CourseLevel *level) {
    if (only_column(level, 'S') < 0) return refuse(level, "it needs one S, the pipe in", 0);
    if (only_column(level, 'E') < 0) return refuse(level, "it needs one E, the pipe out", 0);
    int finish = only_column(level, 'F');
    if (finish < 0) return refuse(level, "it needs one F, the flag", 0);
    level->error[0] = 0;
    level->finish_x = course_level_x(level, finish) + COURSE_CELL / 2;
    find_checkpoints(level);
    return 1;
}

int course_level_parse(const char *text, struct CourseLevel *level) {
    struct Line lines[COURSE_ROWS_MOST];
    int count = 0, number = 0;
    memset(level, 0, sizeof(*level));
    memset(level->cells, NOTHING, sizeof(level->cells));
    while (*text) {
        struct Line line = { text, (int) strcspn(text, "\n"), ++number };
        text += line.length + (text[line.length] == '\n');
        while (line.length > 0 && strchr(" \t\r", line.text[line.length - 1])) line.length--;
        if (line.length > 0 && line.text[0] == ';') continue;
        if (line.length > 0) {
            if (count == COURSE_ROWS_MOST) return refuse(level, "a section over 24 lines high", number);
            lines[count++] = line;
        } else if (count > 0) {
            if (!add_section(level, lines, count)) return 0;
            count = 0;
        }
    }
    if (count > 0 && !add_section(level, lines, count)) return 0;
    if (level->width == 0) return refuse(level, "there's nothing in it", 0);
    return course_level_find_places(level);
}

/* ---- Building ---- */

static struct Color mix(struct Color a, struct Color b, float part) {
    return (struct Color) { a.r + (b.r - a.r) * part, a.g + (b.g - a.g) * part, a.b + (b.b - a.b) * part };
}

static unsigned char shade_channel(float value) { return (unsigned char) (value > 255.f ? 255.f : value + 0.5f); }

/* Lighter the more it faces the light */
static float quad_shade(const struct Point p[4]) {
    struct Point u = { p[1].x - p[0].x, p[1].y - p[0].y, p[1].z - p[0].z };
    struct Point v = { p[2].x - p[1].x, p[2].y - p[1].y, p[2].z - p[1].z };
    struct Point n = { u.y * v.z - u.z * v.y, u.z * v.x - u.x * v.z, u.x * v.y - u.y * v.x };
    float length = sqrtf(n.x * n.x + n.y * n.y + n.z * n.z);
    float facing = length > 0.f ? (n.x * 0.35f + n.y * 0.8f + n.z * 0.48f) / length : 0.f;
    return 0.72f + 0.28f * (facing > 0.f ? facing : 0.f);
}

/* (Past the most it holds, only counted: course_level_build then refuses the level) */
static void add_quad(struct CourseMesh *mesh, const struct Point points[4], const struct Color colors[4]) {
    if (mesh->quad_count++ >= COURSE_QUADS_MOST) return;
    struct CourseQuad *quad = &mesh->quads[mesh->quad_count - 1];
    float shade = quad_shade(points);
    for (int i = 0; i < 4; i++) {
        quad->at[i][0] = (short) lroundf(points[i].x);
        quad->at[i][1] = (short) lroundf(points[i].y);
        quad->at[i][2] = (short) lroundf(points[i].z);
        quad->color[i][0] = shade_channel(colors[i].r * shade);
        quad->color[i][1] = shade_channel(colors[i].g * shade);
        quad->color[i][2] = shade_channel(colors[i].b * shade);
    }
}

static void add_plain_quad(struct CourseMesh *mesh, const struct Point points[4], struct Color color) {
    struct Color colors[4] = { color, color, color, color };
    add_quad(mesh, points, colors);
}

static void add_solid(struct CourseMesh *mesh, const struct Point points[4]) {
    if (mesh->solid_count++ >= COURSE_SOLIDS_MOST) return;
    for (int i = 0; i < 4; i++) {
        short *at = mesh->solids[mesh->solid_count - 1][i];
        at[0] = (short) points[i].x;
        at[1] = (short) points[i].y;
        at[2] = (short) points[i].z;
    }
}

/* A box's side, wound so that it faces out */
static void box_side(struct Box b, enum Side side, struct Point out[4]) {
    const struct Point sides[SIDE_COUNT][4] = {
        [SIDE_TOP] = { { b.x0, b.y1, b.z1 }, { b.x1, b.y1, b.z1 }, { b.x1, b.y1, b.z0 }, { b.x0, b.y1, b.z0 } },
        [SIDE_BOTTOM] = { { b.x0, b.y0, b.z0 }, { b.x1, b.y0, b.z0 }, { b.x1, b.y0, b.z1 }, { b.x0, b.y0, b.z1 } },
        [SIDE_FRONT] = { { b.x0, b.y0, b.z1 }, { b.x1, b.y0, b.z1 }, { b.x1, b.y1, b.z1 }, { b.x0, b.y1, b.z1 } },
        [SIDE_BACK] = { { b.x1, b.y0, b.z0 }, { b.x0, b.y0, b.z0 }, { b.x0, b.y1, b.z0 }, { b.x1, b.y1, b.z0 } },
        [SIDE_LEFT] = { { b.x0, b.y0, b.z0 }, { b.x0, b.y0, b.z1 }, { b.x0, b.y1, b.z1 }, { b.x0, b.y1, b.z0 } },
        [SIDE_RIGHT] = { { b.x1, b.y0, b.z1 }, { b.x1, b.y0, b.z0 }, { b.x1, b.y1, b.z0 }, { b.x1, b.y1, b.z1 } },
    };
    memcpy(out, sides[side], sizeof(sides[side]));
}

static void add_box(struct CourseMesh *mesh, struct Box box, struct Color color) {
    struct Point points[4];
    for (int side = 0; side < SIDE_COUNT; side++) {
        box_side(box, (enum Side) side, points);
        add_plain_quad(mesh, points, color);
    }
}

/* A cone, lighter towards its tip (each side a quad whose last two corners meet there) */
static void add_cone(struct CourseMesh *mesh, struct Point foot, float radius, float height, struct Color color, int sides) {
    struct Color light = { color.r + 34, color.g + 34, color.b + 34 };
    struct Color colors[4] = { color, color, light, light };
    struct Point tip = { foot.x, foot.y + height, foot.z };
    for (int i = 0; i < sides; i++) {
        float a = FULL_TURN * i / sides, b = FULL_TURN * (i + 1) / sides;
        struct Point points[4] = {
            { foot.x + radius * sinf(a), foot.y, foot.z + radius * cosf(a) },
            { foot.x + radius * sinf(b), foot.y, foot.z + radius * cosf(b) }, tip, tip,
        };
        add_quad(mesh, points, colors);
    }
}

static struct Box solid_box(const struct CourseLevel *level, int column, int row) {
    float x = course_level_x(level, column), top = (row + 1) * COURSE_CELL;
    float thickness = cell(level, column, row) == PLANK ? PLANK_THICKNESS : COURSE_CELL;
    return (struct Box) { x, x + COURSE_CELL, top - thickness, top, -COURSE_HALF_DEPTH, COURSE_HALF_DEPTH };
}

/* Does no neighbour of the same kind cover that side of a solid cell? (Planks are too thin to cover one above) */
static int side_shows(const struct CourseLevel *level, int column, int row, enum Side side) {
    char kind = cell(level, column, row);
    switch (side) {
        case SIDE_LEFT: return cell(level, column - 1, row) != kind;
        case SIDE_RIGHT: return cell(level, column + 1, row) != kind;
        case SIDE_TOP: return kind != EARTH || cell(level, column, row + 1) != EARTH;
        case SIDE_BOTTOM: return kind != EARTH || cell(level, column, row - 1) != EARTH;
        default: return 1;
    }
}

static void build_solid(const struct CourseLevel *level, struct CourseMesh *mesh, int column, int row) {
    struct Point points[4];
    for (int side = 0; side < SIDE_COUNT; side++) {
        if (side == SIDE_FRONT || side == SIDE_BACK || !side_shows(level, column, row, (enum Side) side)) continue;
        box_side(solid_box(level, column, row), (enum Side) side, points);
        add_solid(mesh, points);
    }
}

/* Soil, darker the deeper it is, under the top of its own piece of ground (not of one in the air over it) */
static void build_soil(const struct CourseLevel *level, struct CourseMesh *mesh, int column, int row) {
    int top_row = row;
    while (cell(level, column, top_row + 1) == EARTH) top_row++;
    float top = (top_row + 1) * COURSE_CELL;
    struct Point points[4];
    struct Color colors[4];
    for (int side = 0; side < SIDE_COUNT; side++) {
        if (side == SIDE_TOP || !side_shows(level, column, row, (enum Side) side)) continue;
        box_side(solid_box(level, column, row), (enum Side) side, points);
        for (int i = 0; i < 4; i++) {
            float depth = (top - points[i].y) / (4 * COURSE_CELL);
            colors[i] = mix(SOIL_TOP, SOIL_DEEP, depth > 1.f ? 1.f : depth);
        }
        add_quad(mesh, points, colors);
    }
}

/* Grass, hanging over the edges: out over an open side too, clear of the soil's own face; none between two cells of it */
static void build_grass(const struct CourseLevel *level, struct CourseMesh *mesh, int column, int row) {
    struct Box box = solid_box(level, column, row);
    int open_left = side_shows(level, column, row, SIDE_LEFT), open_right = side_shows(level, column, row, SIDE_RIGHT);
    struct Box grass = { box.x0 - (open_left ? GRASS_OVERHANG : 0), box.x1 + (open_right ? GRASS_OVERHANG : 0),
                         box.y1 - GRASS_THICKNESS, box.y1, box.z0 - GRASS_OVERHANG, box.z1 + GRASS_OVERHANG };
    struct Point points[4];
    for (int side = 0; side < SIDE_COUNT; side++) {
        if ((side == SIDE_LEFT && !open_left) || (side == SIDE_RIGHT && !open_right)) continue;
        box_side(grass, (enum Side) side, points);
        add_plain_quad(mesh, points, column % 2 ? GRASS_LIGHT : GRASS_DARK);
    }
}

static void build_plank(const struct CourseLevel *level, struct CourseMesh *mesh, int column, int row) {
    struct Box box = solid_box(level, column, row);
    struct Box board = { box.x0 + 4, box.x1 - 4, box.y0, box.y1, box.z0, box.z1 };
    struct Box beam = { box.x0, box.x1, box.y0 - 14, box.y0, box.z1 - 50, box.z1 - 20 };
    add_box(mesh, board, WOOD);
    add_box(mesh, beam, WOOD_DARK);
}

static void build_pines(const struct CourseLevel *level, struct CourseMesh *mesh) {
    for (int column = PINE_FIRST; column < level->width; column += PINE_EVERY) {
        int row = ground_row(level, column);
        if (row < 0 || cell(level, column, row) != EARTH) continue;
        float x = course_level_x(level, column) + COURSE_CELL / 2, y = (row + 1) * COURSE_CELL;
        float z = -COURSE_HALF_DEPTH + 45;
        struct Box trunk = { x - 9, x + 9, y, y + 60, z - 9, z + 9 };
        add_box(mesh, trunk, TRUNK);
        add_cone(mesh, (struct Point) { x, y + 50, z }, 62, 120, PINE, 8);
        add_cone(mesh, (struct Point) { x, y + 120, z }, 46, 110, PINE, 8);
    }
}

/* Two ranges of them, behind */
static void build_hills(const struct CourseLevel *level, struct CourseMesh *mesh) {
    for (int i = 0; i < HILLS; i++) {
        float x = course_level_x(level, 0) + (i + 0.5f) * level->width * COURSE_CELL / HILLS;
        add_cone(mesh, (struct Point) { x, HILL_FOOT_Y, -2100 }, 1500, 3000 + 260 * (i * 5 % 4), HILL_NEAR, 7);
        add_cone(mesh, (struct Point) { x + 420, HILL_FOOT_Y, -4200 }, 2000, 3600 + 300 * (i * 7 % 5), HILL_FAR, 7);
    }
}

/* The flag: its pole, and its pennant's two sides */
static void build_flag(const struct CourseLevel *level, struct CourseMesh *mesh, int row) {
    float x = level->finish_x, y = row * COURSE_CELL;
    struct Box pole = { x - 8, x + 8, y, y + 620, -98, -82 };
    struct Point low = { x + 8, y + 440, -90 }, tip = { x + 250, y + 520, -90 }, high = { x + 8, y + 600, -90 };
    struct Point front[4] = { low, tip, tip, high }, back[4] = { high, tip, tip, low };
    add_box(mesh, pole, POLE);
    add_plain_quad(mesh, front, PENNANT);
    add_plain_quad(mesh, back, PENNANT);
}

int course_level_build(struct CourseLevel *level, struct CourseMesh *mesh) {
    mesh->quad_count = mesh->solid_count = 0;
    for (int row = 0; row < level->height; row++) {
        for (int column = 0; column < level->width; column++) {
            char kind = cell(level, column, row);
            if (is_solid(kind)) build_solid(level, mesh, column, row);
            if (kind == EARTH) build_soil(level, mesh, column, row);
            if (kind == EARTH && side_shows(level, column, row, SIDE_TOP)) build_grass(level, mesh, column, row);
            if (kind == PLANK) build_plank(level, mesh, column, row);
            if (kind == 'F') build_flag(level, mesh, row);
        }
    }
    build_pines(level, mesh);
    build_hills(level, mesh);
    if (mesh->quad_count <= COURSE_QUADS_MOST && mesh->solid_count <= COURSE_SOLIDS_MOST) return 1;
    return refuse(level, "too much in it: fewer separate blocks and planks", 0);
}

/* ---- The folder of levels ---- */

struct LevelFile { char name[NAME_MOST]; long long changed, size; };
struct LevelFolder { struct LevelFile files[FILES_MOST]; int count; };

static struct {
    int opened; /* (has any been, yet?) */
    struct LevelFolder folder; /* (as it was then) */
    char name[NAME_MOST]; /* (the last opened; "" the built-in one) */
} last;

static int by_name(const void *a, const void *b) {
    return strcmp(((const struct LevelFile *) a)->name, ((const struct LevelFile *) b)->name);
}

static int is_level_name(const char *name) {
    size_t length = strlen(name);
    return name[0] != '.' && length > 4 && length < NAME_MOST && strcmp(name + length - 4, ".txt") == 0;
}

static void list_folder(const char *path, struct LevelFolder *folder) {
    memset(folder, 0, sizeof(*folder));
    DIR *dir = opendir(path);
    if (!dir) return;
    for (struct dirent *entry; (entry = readdir(dir)) && folder->count < FILES_MOST;) {
        char file[PATH_MOST];
        struct stat info;
        if (!is_level_name(entry->d_name)) continue;
        snprintf(file, sizeof(file), "%s/%s", path, entry->d_name);
        if (stat(file, &info) != 0 || !S_ISREG(info.st_mode)) continue;
        struct LevelFile *level = &folder->files[folder->count++];
        snprintf(level->name, sizeof(level->name), "%s", entry->d_name);
        level->changed = info.st_mtime;
        level->size = info.st_size;
    }
    closedir(dir);
    qsort(folder->files, folder->count, sizeof(folder->files[0]), by_name);
}

static int find_file(const struct LevelFolder *folder, const char *name) {
    for (int i = 0; i < folder->count; i++) {
        if (strcmp(folder->files[i].name, name) == 0) return i;
    }
    return -1;
}

static int is_new(const struct LevelFile *file) {
    int before = find_file(&last.folder, file->name);
    if (before < 0) return 1;
    return last.folder.files[before].changed != file->changed || last.folder.files[before].size != file->size;
}

/* Which to open: a file's place in the folder, or the folder's count for the built-in one */
static int choose(const struct LevelFolder *folder, int advance) {
    if (!last.opened) return 0;
    for (int i = 0; i < folder->count; i++) {
        if (is_new(&folder->files[i])) return i;
    }
    int at = last.name[0] ? find_file(folder, last.name) : folder->count;
    if (at < 0) return 0;
    return advance ? (at + 1) % (folder->count + 1) : at;
}

static int read_file(const char *path, const char *name, struct CourseLevel *level) {
    static char text[FILE_MOST + 1];
    char file_path[PATH_MOST];
    snprintf(file_path, sizeof(file_path), "%s/%s", path, name);
    FILE *file = fopen(file_path, "rb");
    if (!file) return refuse(level, "it can't be read", 0);
    size_t length = fread(text, 1, FILE_MOST, file);
    fclose(file);
    text[length] = 0;
    return course_level_parse(text, level);
}

static void log_error(const char *path, const char *name, const char *why) {
    char log_path[PATH_MOST];
    snprintf(log_path, sizeof(log_path), "%s/errors.log", path);
    FILE *file = fopen(log_path, "a");
    if (!file) return;
    fprintf(file, "%s: %s\n", name, why);
    fclose(file);
}

/* ---- Saving ---- */

#define BUILT_NAME "my-level-"
#define BUILT_MOST 99

static int file_exists(const char *path, const char *name) {
    char file_path[PATH_MOST];
    struct stat info;
    snprintf(file_path, sizeof(file_path), "%s/%s", path, name);
    return stat(file_path, &info) == 0;
}

/* The name to save the level last opened by; 0 if they're all taken */
static int name_to_save(const char *path, char name[NAME_MOST]) {
    snprintf(name, NAME_MOST, "%s", last.name);
    if (strncmp(name, BUILT_NAME, strlen(BUILT_NAME)) == 0) return 1;
    for (int i = 1; i <= BUILT_MOST; i++) {
        snprintf(name, NAME_MOST, BUILT_NAME "%d.txt", i);
        if (!file_exists(path, name)) return 1;
    }
    return 0;
}

/* A section's rows, from its highest with anything in it */
static void write_section(FILE *file, const struct CourseLevel *level, int section) {
    int top = level->height - 1;
    while (top > 0) {
        int empty = 1;
        for (int c = 0; c < COURSE_SECTION_WIDTH; c++) empty = empty && level->cells[top][section + c] == NOTHING;
        if (!empty) break;
        top--;
    }
    for (int row = top; row >= 0; row--) fprintf(file, "%.*s\n", COURSE_SECTION_WIDTH, &level->cells[row][section]);
}

/* (not a new file to the next course_level_open, which opens it as the last one) */
static void remember_saved(const char *path, const char *name) {
    static struct LevelFolder folder;
    struct LevelFile *known;
    int now, before = find_file(&last.folder, name);
    snprintf(last.name, sizeof(last.name), "%s", name);
    list_folder(path, &folder);
    now = find_file(&folder, name);
    if (now < 0) return;
    if (before < 0 && last.folder.count == FILES_MOST) return;
    known = &last.folder.files[before >= 0 ? before : last.folder.count++];
    *known = folder.files[now];
}

int course_level_save(const char *path, const struct CourseLevel *level) {
    char name[NAME_MOST], saved[PATH_MOST], writing[PATH_MOST];
    mkdir(path, 0777); /* (there already, usually) */
    if (!name_to_save(path, name)) return 0;
    snprintf(saved, sizeof(saved), "%s/%s", path, name);
    snprintf(writing, sizeof(writing), "%s/.%s", path, name);
    FILE *file = fopen(writing, "wb");
    if (!file) return 0;
    fprintf(file, "; Built by hand, in the game's build mode\n");
    for (int section = 0; section < level->width; section += COURSE_SECTION_WIDTH) {
        if (section > 0) fputc('\n', file);
        write_section(file, level, section);
    }
    int written = !ferror(file);
    if (fclose(file) != 0 || !written || rename(writing, saved) != 0) {
        remove(writing);
        return 0;
    }
    remember_saved(path, name);
    return 1;
}

int course_level_open(const char *path, int advance, struct CourseLevel *level, struct CourseMesh *mesh, int *failed) {
    static struct LevelFolder folder;
    list_folder(path, &folder);
    int chosen = choose(&folder, advance);
    const char *name = chosen < folder.count ? folder.files[chosen].name : "";
    snprintf(last.name, sizeof(last.name), "%s", name);
    last.folder = folder;
    last.opened = 1;
    *failed = 0;
    if (name[0]) {
        if (read_file(path, name, level) && course_level_build(level, mesh)) return chosen + 1;
        log_error(path, name, level->error);
        *failed = 1;
    }
    course_level_parse(course_builtin_text, level);
    course_level_build(level, mesh);
    return chosen + 1;
}
