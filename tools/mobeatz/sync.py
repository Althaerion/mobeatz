#!/usr/bin/env python3
"""Copy a working copy into the volume its tests are built in.

  git ls-files -co --exclude-standard --eol -z | python3 sync.py <working copy> <destination>

Compiling straight from a Windows folder is slow, so the build uses this copy. A file is written
only when its content changed: its time then stays the same and make rebuilds only what changed.
Text files get the line endings of the repository, Git for Windows may have checked them out as CRLF.
"""
import json
import sys
from pathlib import Path

STATE = ".mobeatz-sync.json"


def parse(listing):
    """{path: whether CRLF has to become LF}"""
    files = {}
    for line in listing.split("\0"):
        if "\t" not in line:
            continue
        info, path = line.split("\t", 1)
        words = info.split()
        in_index = words[0][len("i/"):]
        in_worktree = words[1][len("w/"):]
        files[path] = in_worktree in ("crlf", "mixed") and in_index in ("", "lf", "none")
    return files


def sync(host, dest, listing):
    """Bring dest up to date and return the sorted paths that changed"""
    host, dest = Path(host), Path(dest)
    dest.mkdir(parents=True, exist_ok=True)
    state_file = dest / STATE
    old = json.loads(state_file.read_text()) if state_file.exists() else {}
    new = {}
    changed = []
    for path, to_lf in parse(listing).items():
        source, target = host / path, dest / path
        if not source.is_file():  # deleted without `git rm`, or a submodule
            continue
        stat = source.stat()
        new[path] = [stat.st_size, stat.st_mtime_ns, to_lf]
        if old.get(path) == new[path] and target.exists():
            continue
        data = source.read_bytes()
        if to_lf:
            data = data.replace(b"\r\n", b"\n")
        if target.exists() and target.read_bytes() == data:
            continue
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_bytes(data)
        changed.append(path)
    for path in old.keys() - new.keys():
        (dest / path).unlink(missing_ok=True)
        changed.append(path)
    state_file.write_text(json.dumps(new))
    return sorted(changed)


if __name__ == "__main__":
    result = sync(sys.argv[1], sys.argv[2], sys.stdin.buffer.read().decode("utf-8"))
    print(f"{len(result)} files changed" + (": " + ", ".join(result) if 0 < len(result) <= 10 else ""))
