"""
The side course's generated sources (patch_sm64ex.py writes them into the sm64ex checkout): its mesh, collision and
objects, from the text grid in course/ridgeway.txt. An original course, played left to right.

A character of the grid is a cell CELL game units across and high:
  #  earth, grass on top      =  a plank, at the cell's top      .  nothing
  o  a coin                   g  an enemy (the game's Goomba)
  S  the pipe in              F  the finish flag                 E  the pipe out
A line starting with ';' is a comment; a blank line starts the next section, to the right of the one before. Each
section's first ground is a checkpoint.
"""
import math
from dataclasses import dataclass
from pathlib import Path

COURSE = Path(__file__).resolve().parent / "course" / "ridgeway.txt"
CELL = 150
HALF_DEPTH = 150
PLANK_THICKNESS = 40
GRASS_OVERHANG = 10
HILL_FOOT_Y = -2600  # (below the view)
SECTION_WIDTH = 20
CHECKPOINT_COLUMN = 2  # (of each section: clear of the pipe in, in column 1)
LEVEL_EDGE = 8192
UNDER_Y = -6000
QUADS_PER_LOAD = 8  # (32 vertices, what one gsSPVertex loads)

EARTH = "#"
PLANK = "="
SOLID = EARTH + PLANK
KNOWN = SOLID + ".ogSFE"

GRASS_LIGHT, GRASS_DARK = (112, 190, 84), (92, 170, 76)
SOIL_TOP, SOIL_DEEP = (176, 116, 74), (104, 66, 58)
WOOD, WOOD_DARK = (206, 152, 92), (138, 92, 60)
PINE, TRUNK = (48, 128, 98), (110, 76, 56)
HILL_NEAR, HILL_FAR = (126, 172, 150), (150, 182, 204)
POLE, PENNANT = (236, 236, 226), (70, 110, 220)


@dataclass(frozen=True)
class Course:
    rows: tuple  # the lowest row first, all as wide as each other

    @property
    def width(self):
        return len(self.rows[0])

    def at(self, column, row):
        inside = 0 <= row < len(self.rows) and 0 <= column < self.width
        return self.rows[row][column] if inside else "."

    def x(self, column):
        """The left side of a column, game units: the course is centred on the level's middle"""
        return column * CELL - self.width * CELL // 2

    def find(self, kind):
        """[(column, row)] of every cell of that kind, left to right"""
        return [(c, r) for c in range(self.width) for r in range(len(self.rows)) if self.rows[r][c] == kind]

    def ground(self, column):
        """The height of the highest solid cell's top in a column, or None over a gap"""
        tops = [(r + 1) * CELL for r in range(len(self.rows)) if self.at(column, r) in SOLID]
        return max(tops) if tops else None

    def checkpoints(self):
        """[(x, y)]: the middle of CHECKPOINT_COLUMN in each section"""
        columns = range(CHECKPOINT_COLUMN, self.width, SECTION_WIDTH)
        return [(self.x(c) + CELL // 2, self.ground(c)) for c in columns]


def parse(text):
    sections, section = [], []
    for line in text.splitlines() + [""]:
        if line.startswith(";"):
            continue
        if line.strip():
            section.append(line.rstrip())
        elif section:
            sections.append(section)
            section = []
    if not sections:
        raise ValueError("The course is empty")
    height = max(len(s) for s in sections)
    rows = [""] * height
    for section in sections:
        for row in range(height):
            line = section[-1 - row] if row < len(section) else ""
            if len(line) > SECTION_WIDTH:
                raise ValueError(f"Over {SECTION_WIDTH} wide: {line}")
            unknown = set(line) - set(KNOWN)
            if unknown:
                raise ValueError(f"Unknown in the course: {sorted(unknown)}")
            rows[row] += line.ljust(SECTION_WIDTH, ".")
    course = Course(tuple(rows))
    for kind in "SFE":
        if len(course.find(kind)) != 1:
            raise ValueError(f"The course needs exactly one {kind}")
    if course.width * CELL // 2 >= LEVEL_EDGE:
        raise ValueError("The course is longer than a level can be")
    if any(y is None for _, y in course.checkpoints()):
        raise ValueError("Every section's checkpoint column must be ground")
    return course


def load():
    return parse(COURSE.read_text())


def normal(points):
    (ax, ay, az), (bx, by, bz), (cx, cy, cz) = points[:3]
    u, v = (bx - ax, by - ay, bz - az), (cx - bx, cy - by, cz - bz)
    n = (u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0])
    length = math.sqrt(sum(k * k for k in n)) or 1.0
    return tuple(k / length for k in n)


def box_faces(x0, x1, y0, y1, z0, z1):
    """A box's faces by name, each wound so that it faces out"""
    return {
        "top": [(x0, y1, z1), (x1, y1, z1), (x1, y1, z0), (x0, y1, z0)],
        "bottom": [(x0, y0, z0), (x1, y0, z0), (x1, y0, z1), (x0, y0, z1)],
        "front": [(x0, y0, z1), (x1, y0, z1), (x1, y1, z1), (x0, y1, z1)],
        "back": [(x1, y0, z0), (x0, y0, z0), (x0, y1, z0), (x1, y1, z0)],
        "left": [(x0, y0, z0), (x0, y0, z1), (x0, y1, z1), (x0, y1, z0)],
        "right": [(x1, y0, z1), (x1, y0, z0), (x1, y1, z0), (x1, y1, z1)],
    }


def solid_box(course, column, row):
    x, top = course.x(column), (row + 1) * CELL
    bottom = top - (PLANK_THICKNESS if course.at(column, row) == PLANK else CELL)
    return x, x + CELL, bottom, top, -HALF_DEPTH, HALF_DEPTH


def exposed_faces(course, column, row):
    """A solid cell's faces that no neighbour of the same kind covers"""
    kind = course.at(column, row)
    neighbours = {"left": (column - 1, row), "right": (column + 1, row)}
    if kind == EARTH:
        neighbours.update(top=(column, row + 1), bottom=(column, row - 1))
    faces = box_faces(*solid_box(course, column, row))
    return {name: quad for name, quad in faces.items()
            if name not in neighbours or course.at(*neighbours[name]) != kind}


def collision_quads(course):
    quads = []
    for kind in SOLID:
        for column, row in course.find(kind):
            faces = exposed_faces(course, column, row)
            quads += [quad for name, quad in faces.items() if name not in ("front", "back")]
    return quads


class Mesh:
    """Quads of coloured corners, shaded by the way they face"""
    LIGHT = (0.35, 0.8, 0.48)

    def __init__(self):
        self.quads = []

    def add(self, points, colors):
        if not isinstance(colors, list):
            colors = [colors] * 4
        facing = sum(a * b for a, b in zip(normal(points), self.LIGHT))
        shade = 0.72 + 0.28 * max(0.0, facing)
        self.quads.append([(tuple(round(k) for k in p), tuple(min(255, round(k * shade)) for k in c))
                           for p, c in zip(points, colors)])

    def box(self, bounds, color):
        for quad in box_faces(*bounds).values():
            self.add(quad, color)

    def cone(self, x, y, z, radius, height, color, sides=8):
        """A cone, lighter towards its tip (each side a quad whose last two corners meet there)"""
        tip = tuple(min(255, k + 34) for k in color)
        for i in range(sides):
            a, b = (2 * math.pi * k / sides for k in (i, i + 1))
            foot = [(x + radius * math.sin(k), y, z + radius * math.cos(k)) for k in (a, b)]
            self.add([foot[0], foot[1], (x, y + height, z), (x, y + height, z)], [color, color, tip, tip])


def earth_color(y, top):
    depth = min(1.0, (top - y) / (4 * CELL))
    return tuple(round(a + (b - a) * depth) for a, b in zip(SOIL_TOP, SOIL_DEEP))


def mesh_quads(course):
    mesh = Mesh()
    for column, row in course.find(EARTH):
        top = course.ground(column)
        for name, quad in exposed_faces(course, column, row).items():
            if name != "top":
                mesh.add(quad, [earth_color(p[1], top) for p in quad])
        if course.at(column, row + 1) != EARTH:  # (grass, hanging over the edge)
            x0, x1, _, y, z0, z1 = solid_box(course, column, row)
            # (out over an open side too, clear of the soil's own face; none between two cells of grass)
            open_sides = [side for side, c in (("left", column - 1), ("right", column + 1)) if course.at(c, row) != EARTH]
            x0 -= GRASS_OVERHANG if "left" in open_sides else 0
            x1 += GRASS_OVERHANG if "right" in open_sides else 0
            grass = box_faces(x0, x1, y - 34, y, z0 - GRASS_OVERHANG, z1 + GRASS_OVERHANG)
            for side in ["top", "bottom", "front", "back"] + open_sides:
                mesh.add(grass[side], GRASS_LIGHT if column % 2 else GRASS_DARK)
    for column, row in course.find(PLANK):
        x0, x1, y0, y1, z0, z1 = solid_box(course, column, row)
        mesh.box((x0 + 4, x1 - 4, y0, y1, z0, z1), WOOD)
        mesh.box((x0, x1, y0 - 14, y0, z1 - 50, z1 - 20), WOOD_DARK)
    for column in range(3, course.width, 7):  # (pines, along the back edge)
        y = course.ground(column)
        if y is None or course.at(column, y // CELL - 1) != EARTH:
            continue
        x, z = course.x(column) + CELL // 2, -HALF_DEPTH + 45
        mesh.box((x - 9, x + 9, y, y + 60, z - 9, z + 9), TRUNK)
        mesh.cone(x, y + 50, z, 62, 120, PINE)
        mesh.cone(x, y + 120, z, 46, 110, PINE)
    for i in range(12):  # (two ranges of hills behind)
        x = course.x(0) + (i + 0.5) * course.width * CELL / 12
        mesh.cone(x, HILL_FOOT_Y, -2100, 1500, 3000 + 260 * (i * 5 % 4), HILL_NEAR, sides=7)
        mesh.cone(x + 420, HILL_FOOT_Y, -4200, 2000, 3600 + 300 * (i * 7 % 5), HILL_FAR, sides=7)
    column, row = course.find("F")[0]
    x, y = course.x(column) + CELL // 2, row * CELL
    mesh.box((x - 8, x + 8, y, y + 620, -98, -82), POLE)
    for side in (0, 1):  # (the pennant, both its sides)
        points = [(x + 8, y + 440, -90), (x + 250, y + 520, -90), (x + 250, y + 520, -90), (x + 8, y + 600, -90)]
        mesh.add(points[::-1] if side else points, PENNANT)
    return mesh.quads


def objects(course):
    """[(model, x, y, z, yaw, parameters, behaviour)]"""
    def place(kind, model, behavior, lift=0, yaw=0, parameters=0):
        return [(model, course.x(c) + CELL // 2, r * CELL + lift, 0, yaw, parameters, behavior)
                for c, r in course.find(kind)]
    return (place("S", "MODEL_CASTLE_GROUNDS_WARP_PIPE", "bhvWarpPipe", yaw=90, parameters=0x000A0000)
            + place("E", "MODEL_CASTLE_GROUNDS_WARP_PIPE", "bhvWarpPipe", yaw=-90, parameters=0x000B0000)
            + place("o", "MODEL_YELLOW_COIN", "bhvYellowCoin", lift=40)
            + place("g", "MODEL_GOOMBA", "bhvGoomba"))


def objects_c(course):
    return "".join(f"        OBJECT({model}, {x}, {y}, {z}, 0, {yaw}, 0, {parameters:#010x}, {behavior}),\n"
                   for model, x, y, z, yaw, parameters, behavior in objects(course))


def level_c(course):
    """The mesh's display list, and the collision"""
    quads = mesh_quads(course)
    out = ["/* Generated by course_gen.py from course/ridgeway.txt */\n", "static const Vtx course_vertices[] = {\n"]
    for quad in quads:
        out += [f"    {{{{{{ {x}, {y}, {z} }}, 0, {{ 0, 0 }}, {{ {r}, {g}, {b}, 255 }}}}}},\n"
                for (x, y, z), (r, g, b) in quad]
    out.append("};\nconst Gfx course_dl[] = {\n    gsDPPipeSync(),\n    gsSPClearGeometryMode(G_LIGHTING),\n"
               "    gsSPTexture(0xFFFF, 0xFFFF, 0, G_TX_RENDERTILE, G_OFF),\n"
               "    gsDPSetCombineMode(G_CC_SHADE, G_CC_SHADE),\n")
    for first in range(0, len(quads), QUADS_PER_LOAD):
        count = min(QUADS_PER_LOAD, len(quads) - first)
        out.append(f"    gsSPVertex(course_vertices + {first * 4}, {count * 4}, 0),\n")
        out += [f"    gsSP2Triangles({v}, {v + 1}, {v + 2}, 0, {v}, {v + 2}, {v + 3}, 0),\n"
                for v in range(0, count * 4, 4)]
    out.append("    gsDPPipeSync(),\n    gsSPSetGeometryMode(G_LIGHTING),\n    gsSPEndDisplayList(),\n};\n")

    edge = LEVEL_EDGE - 192
    under = [(-edge, UNDER_Y, edge), (edge, UNDER_Y, edge), (edge, UNDER_Y, -edge), (-edge, UNDER_Y, -edge)]
    solid = collision_quads(course) + [under]
    out.append(f"const Collision course_collision[] = {{\n    COL_INIT(),\n    COL_VERTEX_INIT({len(solid) * 4}),\n")
    out += [f"    COL_VERTEX({x}, {y}, {z}),\n" for quad in solid for x, y, z in quad]
    out.append(f"    COL_TRI_INIT(SURFACE_DEFAULT, {len(solid) * 2}),\n")
    out += [f"    COL_TRI({v}, {v + 1}, {v + 2}), COL_TRI({v}, {v + 2}, {v + 3}),\n" for v in range(0, len(solid) * 4, 4)]
    out.append("    COL_TRI_STOP(),\n    COL_END(),\n};\n")
    return "".join(out)


def facts_h(course):
    """What the course's rules need to know of it (unity_course.inc.h)"""
    points = course.checkpoints()
    finish = course.x(course.find("F")[0][0]) + CELL // 2
    return (f"#define COURSE_FINISH_X {finish}.f\n#define COURSE_CHECKPOINTS {len(points)}\n"
            "static const s16 course_checkpoints[COURSE_CHECKPOINTS][2] = {\n"
            + "".join(f"    {{ {x}, {y} }},\n" for x, y in points) + "};\n")
