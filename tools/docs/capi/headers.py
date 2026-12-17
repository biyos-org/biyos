import argparse
import json
import re
import sys
from pathlib import Path

DEFINE = re.compile(r"^#define (BIYOS_\w+) \(?(-?\d+)\)?$", re.M)
MACRO = re.compile(r"^#define (BIYOS_\w+) (.+)$", re.M)
STATEMENT = re.compile(r"^(?:BIYOS_API|typedef) [^;]*;", re.M)
STRUCT = re.compile(r"^typedef struct (BIYOS_\w+)\n\{[^}]*\} \1;", re.M)
NAME = re.compile(r"\(?\*?(BIYOS_\w+)\)?\s*(?:\(|;)")
API = "BIYOS_API"
PREFIX = API + " "
WIDTH = 76


def _dedent(line):
    indent = " " * len(PREFIX)
    return line[len(PREFIX) :] if line.startswith(indent) else line


def _wrapped(line):
    if "\n" in line or len(line) <= WIDTH or "(" not in line:
        return line
    head, _, tail = line.partition("(")
    joint = ",\n" + " " * (len(head) + 1)
    return head + "(" + joint.join(tail.split(", "))


def _shown(statement):
    if not statement.startswith(PREFIX):
        return statement
    first, *rest = statement[len(PREFIX) :].split("\n")
    return _wrapped("\n".join([first, *map(_dedent, rest)]))


def _named(statement):
    found = NAME.findall(statement)
    return found[0] if found else None


def read(include):
    paths = sorted(Path(include).glob("*.h"))
    if not paths:
        raise FileNotFoundError(f"no headers in {include}")
    values = {}
    declarations = {}
    for path in paths:
        text = path.read_text()
        values.update(
            (name, int(value)) for name, value in DEFINE.findall(text)
        )
        for match in STATEMENT.finditer(text):
            name = _named(match.group())
            if name:
                declarations[name] = _shown(match.group())
        for match in STRUCT.finditer(text):
            declarations[match.group(1)] = match.group()
    return values, declarations


def macros(include):
    found = {}
    for path in sorted(Path(include).glob("*.h")):
        found.update(MACRO.findall(path.read_text()))
    found.pop(API, None)
    return found


def arguments():
    parser = argparse.ArgumentParser()
    parser.add_argument("--headers", type=Path, required=True)
    parser.add_argument("--json", action="store_true", required=True)
    return parser.parse_args()


def main():
    include = arguments().headers
    declarations = read(include)[1]
    shown = {"macros": macros(include), "declarations": declarations}
    print(json.dumps(shown, indent=2))
    return 0


if __name__ == "__main__":
    sys.exit(main())
