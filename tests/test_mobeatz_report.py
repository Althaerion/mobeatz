"""Tests of tools/mobeatz/report.py: python3 -m unittest tests/test_mobeatz_report.py"""
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent / "tools" / "mobeatz"))
import report  # noqa: E402

PASSING = '<testcase name="ok" status="run" classname="A"/>'
FAILING = '<testcase name="bad" status="run" classname="A"><failure message="1 is not 2">1 is not 2</failure></testcase>'


class ReportTest(unittest.TestCase):
    def summarize(self, cases, known=()):
        with tempfile.TemporaryDirectory() as folder:
            file = Path(folder) / "result.xml"
            file.write_text(f"<testsuites><testsuite>{cases}</testsuite></testsuites>")
            return report.summarize(set(known), [file])

    def test_a_failure_is_named_and_fails_the_run(self):
        lines, good = self.summarize(PASSING + FAILING)
        self.assertFalse(good)
        self.assertEqual(lines, ["FAILED A.bad", "    1 is not 2", "1 passed, 1 failed, 0 known failures, 0 skipped"])

    def test_a_known_failure_is_named_but_does_not_fail_the_run(self):
        lines, good = self.summarize(PASSING + FAILING, ["A.bad"])
        self.assertTrue(good)
        self.assertIn("known failure of the original: A.bad", lines)

    def test_a_known_failure_that_passes_is_pointed_out(self):
        lines, good = self.summarize(PASSING, ["A.ok"])
        self.assertTrue(good)
        self.assertIn("known failure passes now, remove it from the list: A.ok", lines)

    def test_a_run_without_tests_is_not_good(self):
        self.assertFalse(self.summarize("")[1])


if __name__ == "__main__":
    unittest.main()
