#!/usr/bin/env python3
"""Summary of test results in the XML form of Google Test, Qt Quick Test (junitxml) or Gradle.

  python3 report.py <known failures file> <xml file>...

Exits with 1 when a test failed that is not a known failure, or when no test ran.
"""
import sys
import xml.etree.ElementTree as ET


def read_known(path):
    with open(path, encoding="utf-8") as lines:
        names = (line.strip() for line in lines)
        return {name for name in names if name and not name.startswith("#")}


def summarize(known, files):
    """(lines to print, whether the run is good)"""
    passed, skipped, expected, fixed, failed = 0, 0, [], [], []
    for file in files:
        for case in ET.parse(file).iter("testcase"):
            suite = case.get("classname", "")
            if suite.startswith("org.cagnulen.qdomyoszwift."):
                suite = suite.rsplit(".", 1)[1]
            name = f"{suite}.{case.get('name')}"
            problems = case.findall("failure") + case.findall("error")
            if problems and name in known:
                expected.append(name)
            elif problems:
                failed.append((name, problems))
            elif case.find("skipped") is not None or case.get("status") == "notrun":
                skipped += 1
            else:
                passed += 1
                if name in known:
                    fixed.append(name)
    lines = []
    for name, problems in failed:
        lines.append(f"FAILED {name}")
        for problem in problems:
            text = (problem.text or problem.get("message") or "").strip()
            lines += ["    " + line for line in text.splitlines()[:12]]
    lines += [f"known failure of the original: {name}" for name in expected]
    lines += [f"known failure passes now, remove it from the list: {name}" for name in fixed]
    lines.append(f"{passed} passed, {len(failed)} failed, {len(expected)} known failures, {skipped} skipped")
    return lines, not failed and passed + len(expected) > 0


if __name__ == "__main__":
    output, good = summarize(read_known(sys.argv[1]), sys.argv[2:])
    print("\n".join(output))
    sys.exit(0 if good else 1)
