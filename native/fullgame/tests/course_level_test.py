"""Builds and runs course_level_test.c and course_edit_test.c, and makes a page of Ridgeway with the viewer: python3 course_level_test.py"""
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

GAME = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(GAME))
import course_view


class CourseLevelTest(unittest.TestCase):
    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.folder = Path(folder.name)

    def test_level_files(self):
        program = course_view.build(GAME / "tests/course_level_test.c", self.folder)
        result = subprocess.run([program], capture_output=True, text=True)
        self.assertEqual(result.returncode, 0, result.stdout)

    def test_building_a_level(self):
        program = course_view.build(GAME / "tests/course_edit_test.c", self.folder)
        result = subprocess.run([program, self.folder], capture_output=True, text=True)
        self.assertEqual(result.returncode, 0, result.stdout)

    def test_viewer_shows_ridgeway(self):
        page = self.folder / "ridgeway.html"
        course_view.write_page(GAME / "course/ridgeway.txt", page)
        text = page.read_text()
        self.assertIn('"quads":[', text)
        self.assertNotIn("/*LEVEL*/", text)

    def test_viewer_says_why_a_file_is_no_level(self):
        bad = self.folder / "bad.txt"
        bad.write_text("##?#\n")
        with self.assertRaisesRegex(SystemExit, "line 1"):
            course_view.write_page(bad, self.folder / "bad.html")


if __name__ == "__main__":
    unittest.main()
