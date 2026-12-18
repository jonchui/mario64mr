"""Tests of the side course's generator (course_gen.py): python3 course_gen_test.py"""
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
import course_gen

SMALL = "..o\n.S.F.E\n######\n"


class ParseTest(unittest.TestCase):
    def test_refuses_what_is_not_a_course(self):
        cases = {
            "empty": "",
            "an unknown character": SMALL.replace("o", "?"),
            "no finish": SMALL.replace("F", "."),
            "two ways in": SMALL.replace("o", "S"),
            "too wide a section": SMALL + "#" * 21 + "\n",
            "longer than a level": SMALL + "\n####\n" * 6,
            "a checkpoint over a gap": SMALL + "\n#..#\n",
        }
        for name, text in cases.items():
            with self.subTest(name), self.assertRaises(ValueError):
                course_gen.parse(text)

    def test_sections_go_left_to_right_on_the_same_ground(self):
        course = course_gen.parse(SMALL + "\n####\n")
        self.assertEqual(course.width, 40)
        self.assertEqual(course.ground(0), course.ground(20))
        self.assertIsNone(course.ground(10))


class GeometryTest(unittest.TestCase):
    def setUp(self):
        self.course = course_gen.load()

    def test_box_faces_face_out(self):
        out = {"top": (0, 1, 0), "bottom": (0, -1, 0), "front": (0, 0, 1), "back": (0, 0, -1),
               "left": (-1, 0, 0), "right": (1, 0, 0)}
        for name, quad in course_gen.box_faces(0, 10, 0, 10, 0, 10).items():
            with self.subTest(name):
                self.assertEqual(tuple(round(k) for k in course_gen.normal(quad)), out[name])

    def test_no_checkpoint_is_on_a_pipe(self):
        pipes = {self.course.x(c) + course_gen.CELL // 2 for kind in "SE" for c, _ in self.course.find(kind)}
        self.assertTrue(pipes.isdisjoint(x for x, _ in self.course.checkpoints()))

    def test_everything_is_inside_the_level(self):
        for quad in course_gen.collision_quads(self.course):
            for x, _, _ in quad:
                self.assertLess(abs(x), course_gen.LEVEL_EDGE)
        for quad in course_gen.mesh_quads(self.course):
            for point, _ in quad:
                self.assertTrue(all(abs(k) < 32768 for k in point))

    def test_buried_faces_are_left_out(self):
        self.assertNotIn("top", course_gen.exposed_faces(self.course, 8, 0))
        self.assertIn("top", course_gen.exposed_faces(self.course, 0, 0))


if __name__ == "__main__":
    unittest.main()
