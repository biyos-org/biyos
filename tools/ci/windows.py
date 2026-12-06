import argparse
import re
import sys
from pathlib import Path

MACROS = {
    "cdecl",
    "far",
    "hyper",
    "interface",
    "max",
    "min",
    "near",
    "pascal",
    "small",
}
GUARDS = ("NOMINMAX", "WIN32_LEAN_AND_MEAN")
SUFFIXES = {".c", ".h", ".cpp", ".hpp"}
IDENTIFIER = re.compile(r"[A-Za-z_][A-Za-z0-9_]*")
INCLUDE = re.compile(r"#\s*include\s*[<\"]windows\.h[>\"]", re.IGNORECASE)


def clashing(header):
    problems = []
    lines = header.read_text().splitlines()
    for number, line in enumerate(lines, 1):
        for name in sorted(MACROS & set(IDENTIFIER.findall(line))):
            problems.append(f"{header}:{number}: {name} is a windows.h macro")
    return problems


def guarded(guard, text):
    return re.search(rf"#\s*define\s+{guard}\b", text) is not None


def unguarded(source):
    text = source.read_text()
    found = INCLUDE.search(text)
    if not found:
        return []
    before = text[: found.start()]
    return [
        f"{source}: windows.h before {guard}"
        for guard in GUARDS
        if not guarded(guard, before)
    ]


def files(folder):
    return sorted(
        path
        for path in folder.rglob("*")
        if path.is_file() and path.suffix in SUFFIXES
    )


def check(headers, sources):
    problems = []
    for header in files(headers):
        problems += clashing(header)
    for folder in sources:
        for source in files(folder):
            problems += unguarded(source)
    return problems


def arguments():
    parser = argparse.ArgumentParser()
    parser.add_argument("--headers", type=Path, required=True)
    parser.add_argument("--sources", type=Path, nargs="+", required=True)
    return parser.parse_args()


def main():
    problems = check(**vars(arguments()))
    for problem in problems:
        print(problem)
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main())
