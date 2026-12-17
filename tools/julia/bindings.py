import argparse
import json
import sys
from pathlib import Path

import translate

DOC = '''"""
Bindings to `biyos.h`: one function per entry point under its C name, one
constant per macro.
"""'''
OPEN = "module LibBiyos"
LIBRARY = "using ..Biyos: libbiyos"
CLOSE = "end"
RULES = {
    "alias": translate.alias,
    "structure": translate.structure,
    "function": translate.function,
}


def kind_of(text):
    if not text.startswith("typedef "):
        return "function"
    return "structure" if "{" in text else "alias"


def translated(declarations, kind):
    return [
        RULES[kind](name, text)
        for name, text in declarations.items()
        if kind_of(text) == kind
    ]


def module(header):
    declarations = header["declarations"]
    macros = header["macros"].items()
    constants = [translate.macro(name, text) for name, text in macros]
    blocks = [
        DOC + "\n" + OPEN,
        LIBRARY,
        "\n".join(translated(declarations, "alias")),
        *translated(declarations, "structure"),
        "\n".join(constants),
        *translated(declarations, "function"),
        CLOSE,
    ]
    return "\n\n".join(blocks) + "\n"


def stale(path, text):
    if not path.is_file():
        return f"{path}: missing"
    if path.read_text() != text:
        return f"{path}: differs from the header, regenerate it with --out"
    return None


def arguments():
    parser = argparse.ArgumentParser()
    mode = parser.add_mutually_exclusive_group(required=True)
    mode.add_argument("--out", type=Path)
    mode.add_argument("--check", type=Path)
    return parser.parse_args()


def main():
    given = arguments()
    text = module(json.load(sys.stdin))
    if given.out:
        given.out.write_text(text)
        return 0
    problem = stale(given.check, text)
    if problem:
        print(problem)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
