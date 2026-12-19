"""
A side course's level as a 3D page to look round in a browser, made by the game's own code (course_level.c); or why the
file can't be played:
    python3 course_view.py level.txt [page.html]
"""
import subprocess
import sys
import tempfile
from pathlib import Path

import patch_sm64ex

HERE = Path(__file__).resolve().parent


def build(source, folder):
    """A C program of a source file here with course_level.c, for this computer"""
    (folder / "course_builtin.inc.h").write_text(patch_sm64ex.course_builtin_h(HERE / "course/ridgeway.txt"))
    program = folder / source.stem
    subprocess.run(["cc", "-std=gnu99", "-O1", "-w", f"-I{HERE}", f"-I{folder}", source, HERE / "course_level.c",
                    HERE / "course_edit.c", "-lm", "-o", program], check=True)
    return program


def write_page(level, page):
    with tempfile.TemporaryDirectory() as folder:
        result = subprocess.run([build(HERE / "course_dump.c", Path(folder)), level], capture_output=True, text=True)
    if result.returncode:
        raise SystemExit(result.stderr.strip())
    name = level.stem.replace("-", " ").replace("_", " ").title()
    name = name.replace("&", "&amp;").replace("<", "&lt;")
    template = (HERE / "course_view.template").read_text()
    page.write_text(template.replace("/*LEVEL*/", result.stdout.strip()).replace("LEVEL_NAME", name))


def main():
    if len(sys.argv) not in (2, 3):
        raise SystemExit(__doc__)
    level = Path(sys.argv[1])
    page = Path(sys.argv[2]) if len(sys.argv) == 3 else level.with_suffix(".html")
    write_page(level, page)
    print(page)


if __name__ == "__main__":
    main()
