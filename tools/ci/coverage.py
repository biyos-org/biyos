"""List the lines a diff adds that no test runs.

Reads a unified diff on standard input and lcov exports, from
``llvm-cov export -format=lcov`` or ``coverage lcov``. A line is listed when
the diff adds it under one of the source folders and every export that maps
it gives it no hit. A line no export maps, and a line made only of braces,
brackets and separators, is never listed. Names in an export are absolute or
relative to the root. The exit status is 0 whatever is found.
"""

import argparse
import re
import sys
from pathlib import Path, PurePosixPath

HUNK = re.compile(r"^@@ -\d+(?:,\d+)? \+(\d+)(?:,\d+)? @@")
BARE = re.compile(r"^[\s{}()\[\];,]*$")
TITLE = "## Added lines no test runs"


def target_of(header):
    name = header[len("+++ ") :].split("\t")[0]
    if name == "/dev/null":
        return None
    return name[len("b/") :] if name.startswith("b/") else name


def added_lines(diff):
    """Map each file the diff adds to onto ``{line: text}``."""
    added = {}
    path = None
    number = 0
    in_header = True
    for line in diff.splitlines():
        if line.startswith("diff --git "):
            path, in_header = None, True
        elif in_header and line.startswith("+++ "):
            path = target_of(line)
        elif hunk := HUNK.match(line):
            number, in_header = int(hunk.group(1)), False
        elif in_header or path is None:
            continue
        elif line.startswith("+"):
            added.setdefault(path, {})[number] = line[1:]
            number += 1
        elif line.startswith(" "):
            number += 1
    return added


def relative_name(name, root):
    path = PurePosixPath(name)
    if not path.is_absolute():
        return path.as_posix()
    if not path.is_relative_to(root):
        return None
    return path.relative_to(root).as_posix()


def hits_of(lcov, root, hits):
    """Add the hits of one lcov export to ``{file: {line: hits}}``."""
    lines = None
    for record in lcov.splitlines():
        key, _, value = record.partition(":")
        if key == "SF":
            name = relative_name(value, root)
            lines = None if name is None else hits.setdefault(name, {})
        elif key == "DA" and lines is not None:
            line, count = (int(field) for field in value.split(",")[:2])
            lines[line] = max(lines.get(line, 0), count)
    return hits


def under(path, sources):
    return any(PurePosixPath(path).is_relative_to(s) for s in sources)


def untested(added, hits, sources):
    """Map each file onto the added lines no test runs, ``{line: text}``."""
    found = {}
    for path in sorted(added):
        if not under(path, sources):
            continue
        counts = hits.get(path, {})
        lines = {
            line: text
            for line, text in sorted(added[path].items())
            if counts.get(line) == 0 and not BARE.match(text)
        }
        if lines:
            found[path] = lines
    return found


def report(found):
    if not found:
        return f"{TITLE}\n\nEvery added line runs in a test.\n"
    parts = [TITLE]
    for path, lines in found.items():
        listed = "\n".join(f"{line}: {text}" for line, text in lines.items())
        parts.append(f"### {path}: {len(lines)}\n\n```text\n{listed}\n```")
    return "\n\n".join(parts) + "\n"


def arguments():
    parser = argparse.ArgumentParser()
    parser.add_argument("--root", type=Path, required=True)
    parser.add_argument("--exports", type=Path, nargs="+", required=True)
    parser.add_argument("--sources", nargs="+", required=True)
    return parser.parse_args()


def main():
    options = arguments()
    root = PurePosixPath(options.root.resolve().as_posix())
    hits = {}
    for export in options.exports:
        hits_of(export.read_text(), root, hits)
    added = added_lines(sys.stdin.read())
    print(report(untested(added, hits, options.sources)), end="")
    return 0


if __name__ == "__main__":
    sys.exit(main())
