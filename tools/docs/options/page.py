import argparse
import json
from pathlib import Path

import biyos

import catalog
import entries


def arguments():
    parser = argparse.ArgumentParser()
    parser.add_argument("--header", type=Path, required=True)
    parser.add_argument("--out", type=Path, required=True)
    return parser.parse_args()


def main():
    given = arguments()
    with biyos.Env() as env:
        options = catalog.read(env, given.header.read_text())
    given.out.mkdir(exist_ok=True)
    text = "\n\n".join(entries.entry(option) for option in options) + "\n"
    (given.out / "options.md").write_text(text)
    names = entries.targets(options, given.out.parent)
    (given.out / "names.json").write_text(json.dumps(names, indent=1) + "\n")


if __name__ == "__main__":
    main()
