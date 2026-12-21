"""Tests of tools/mobeatz/sync.py: python3 -m unittest tests/test_mobeatz_sync.py"""
import os
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent / "tools" / "mobeatz"))
import sync  # noqa: E402


def entry(index, worktree, path):
    """One line of `git ls-files --eol -z`"""
    return f"i/{index:<5} w/{worktree:<5} attr/{'':<17}\t{path}\0"


class SyncTest(unittest.TestCase):
    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.host = Path(folder.name) / "host with space"
        self.dest = Path(folder.name) / "dest"
        self.host.mkdir()

    def write(self, path, data):
        target = self.host / path
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_bytes(data)

    def sync(self, *entries):
        return sync.sync(self.host, self.dest, "".join(entries))

    def test_line_endings_are_those_of_the_repository(self):
        self.write("src/tracked.cpp", b"a\r\nb\r\n")
        self.write("src/new.cpp", b"a\r\nb\r\n")
        self.write("src/crlf in repo.txt", b"a\r\nb\r\n")
        self.write("src/icon.png", b"\x00\r\n")
        self.sync(entry("lf", "crlf", "src/tracked.cpp"), entry("", "crlf", "src/new.cpp"),
                  entry("crlf", "crlf", "src/crlf in repo.txt"), entry("-text", "-text", "src/icon.png"))
        self.assertEqual((self.dest / "src/tracked.cpp").read_bytes(), b"a\nb\n")
        self.assertEqual((self.dest / "src/new.cpp").read_bytes(), b"a\nb\n")
        self.assertEqual((self.dest / "src/crlf in repo.txt").read_bytes(), b"a\r\nb\r\n")
        self.assertEqual((self.dest / "src/icon.png").read_bytes(), b"\x00\r\n")

    def test_only_changed_content_gets_a_new_time(self):
        listing = entry("lf", "lf", "a.cpp"), entry("lf", "lf", "b.cpp")
        self.write("a.cpp", b"1")
        self.write("b.cpp", b"1")
        self.sync(*listing)
        for name in ("a.cpp", "b.cpp"):
            os.utime(self.dest / name, (1000, 1000))
        self.write("a.cpp", b"2")
        self.write("b.cpp", b"1")  # touched, as git does when it switches branches
        os.utime(self.host / "b.cpp", (5000, 5000))
        self.assertEqual(self.sync(*listing), ["a.cpp"])
        self.assertGreater((self.dest / "a.cpp").stat().st_mtime, 1000)
        self.assertEqual((self.dest / "b.cpp").stat().st_mtime, 1000)

    def test_removed_files_disappear_and_build_output_stays(self):
        self.write("a.cpp", b"1")
        self.write("b.cpp", b"1")
        self.sync(entry("lf", "lf", "a.cpp"), entry("lf", "lf", "b.cpp"))
        (self.dest / "generated.o").write_bytes(b"x")
        (self.host / "a.cpp").unlink()
        # git still lists a tracked file that was deleted without `git rm`
        self.assertEqual(self.sync(entry("lf", "", "a.cpp")), ["a.cpp", "b.cpp"])
        self.assertEqual(sorted(p.name for p in self.dest.iterdir()), [sync.STATE, "generated.o"])


if __name__ == "__main__":
    unittest.main()
