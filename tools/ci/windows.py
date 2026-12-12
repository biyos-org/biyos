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
RAW_PREFIXES = {"R", "u8R", "uR", "UR", "LR"}
QUOTES = "\"'"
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


def comment_end(text, start):
    if text.startswith("//", start):
        found = text.find("\n", start)
        return len(text) if found < 0 else found
    found = text.find("*/", start + 2)
    return len(text) if found < 0 else found + 2


def quoted_end(text, start):
    index = start + 1
    while index < len(text) and text[index] not in (text[start], "\n"):
        index += 2 if text[index] == "\\" else 1
    return index + 1


def raw_end(text, start):
    opening = text.find("(", start)
    if opening < 0:
        return len(text)
    closing = ")" + text[start + 1 : opening] + '"'
    found = text.find(closing, opening)
    return len(text) if found < 0 else found + len(closing)


def word_end(text, start):
    extra = ".'" if text[start].isdigit() else ""
    index = start
    while index < len(text) and (
        text[index].isalnum() or text[index] in "_" + extra
    ):
        index += 1
    return index


def token_end(text, start):
    if text.startswith(("//", "/*"), start):
        return comment_end(text, start)
    if text[start] in QUOTES:
        return quoted_end(text, start)
    if not (text[start].isalnum() or text[start] == "_"):
        return start + 1
    end = word_end(text, start)
    if text[start:end] in RAW_PREFIXES and text.startswith('"', end):
        return raw_end(text, end)
    return end


def tokens(text):
    start = 0
    while start < len(text):
        end = token_end(text, start)
        token = text[start:end]
        if not token.isspace() and not token.startswith(("//", "/*")):
            yield start, token
        start = end


def macro(token):
    return token.isidentifier() and token.isupper()


def raw(token):
    prefix, quote, _ = token.partition('"')
    return bool(quote) and prefix in RAW_PREFIXES


def raw_in_macros(source):
    text = source.read_text()
    problems = []
    opened = []
    previous = ""
    for start, token in tokens(text):
        if token == "(":
            opened.append(macro(previous))
        elif token == ")" and opened:
            opened.pop()
        elif raw(token) and any(opened):
            line = text.count("\n", 0, start) + 1
            problems.append(f"{source}:{line}: raw string in a macro")
        previous = token
    return problems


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
            problems += raw_in_macros(source)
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
