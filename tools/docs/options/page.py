import argparse
import json
from pathlib import Path

import entries
import table


def arguments():
    parser = argparse.ArgumentParser()
    parser.add_argument("--library", type=Path, required=True)
    parser.add_argument("--out", type=Path, required=True)
    return parser.parse_args()


def main():
    given = arguments()
    options = table.read(given.library)
    given.out.mkdir(exist_ok=True)
    text = "\n\n".join(entries.entry(option) for option in options) + "\n"
    (given.out / "options.md").write_text(text)
    names = entries.targets(options, given.out.parent)
    (given.out / "names.json").write_text(json.dumps(names, indent=1) + "\n")


if __name__ == "__main__":
    main()
