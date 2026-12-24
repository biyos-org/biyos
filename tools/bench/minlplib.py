"""Regenerate the MINLPLib subsets from the site's instance data.

Run by hand on a downloaded ``instancedata.csv``::

    python3 -I tools/bench/minlplib.py --csv instancedata.csv \\
        --list bench/lists/minlplib.txt --subsets bench/lists/subsets

Each subset of ``SUBSETS`` is a file of that folder, one name a line. The
list keeps every URL and hash; the script only sets the ``opt=`` field of
each instance of a subset with a known optimum, and drops it everywhere
else.
"""

import argparse
import csv
import math
import sys
from collections.abc import Callable
from dataclasses import dataclass
from pathlib import Path

DISCRETE = ("nbinvars", "nintvars")
OTHER = ("nsemi", "nsos1", "nsos2")
CONVEX = "True"
SOLVED = 1e-6
OPTIMUM = "opt="


@dataclass(frozen=True)
class Subset:
    header: tuple[str, ...]
    holds: Callable[[dict[str, str]], bool]


def absent(row, columns):
    """Whether a row of the instance data counts none in these columns."""
    return all(row[column] == "0" for column in columns)


def continuous(row):
    """Whether a row of the instance data has no discrete variable."""
    return absent(row, DISCRETE)


def convex_integer(row):
    """Whether a row is convex but for its binary and integer variables."""
    plain = not continuous(row) and absent(row, OTHER)
    return plain and row["convex"] == CONVEX


NLP = Subset(
    header=(
        "# The MINLPLib instances of minlplib.txt with no binary or integer",
        "# variable, from the site's instancedata.csv.",
        "# Written by tools/bench/minlplib.py.",
    ),
    holds=continuous,
)
CONVEX_INTEGER = Subset(
    header=(
        "# The MINLPLib instances of minlplib.txt the site marks convex, with",
        "# a binary or integer variable and no semi-continuous variable,",
        "# semi-integer variable or special ordered set, from the site's",
        "# instancedata.csv.",
        "# Written by tools/bench/minlplib.py.",
    ),
    holds=convex_integer,
)
SUBSETS = {
    "minlplib-nlp.txt": NLP,
    "minlplib-convex.txt": CONVEX_INTEGER,
}


def optimum_of(row):
    """The primal bound when the bounds of the row close the gap.

    ``SOLVED`` is the relative gap of the site's rule for a solved
    instance. The bound goes back through ``repr``, so the list holds a
    plain decimal whatever the file gave.
    """
    try:
        gap = abs(float(row["gap"]))
        bound = float(row["primalbound"])
    except ValueError:
        return None
    if not math.isfinite(bound) or not gap <= SOLVED:
        return None
    return repr(bound)


def rows_in(path):
    """The rows of the instance data by name."""
    with path.open(newline="", encoding="utf-8") as file:
        reader = csv.DictReader(file, delimiter=";")
        return {row["name"]: row for row in reader}


def names_of(lines):
    """The instance names of a list, in its order."""
    return [
        line.split()[0]
        for line in lines
        if line.strip() and not line.lstrip().startswith("#")
    ]


def selected(names, rows, subset):
    """The names whose row the subset holds, in list order."""
    return [name for name in names if name in rows and subset.holds(rows[name])]


def with_optimum(line, optimum):
    """A list line with its ``opt=`` field replaced by ``optimum``."""
    fields = line.split()
    if fields[-1].startswith(OPTIMUM):
        fields.pop()
    if optimum is not None:
        fields.append(OPTIMUM + optimum)
    return " ".join(fields)


def updated(lines, optima):
    """The list lines with the optimum of each instance set or dropped."""
    names = set(names_of(lines))
    result = []
    for line in lines:
        fields = line.split()
        if fields and fields[0] in names:
            line = with_optimum(line, optima.get(fields[0]))
        result.append(line)
    return result


def regenerate(table, listing, folder):
    """Write the subsets and the optima of the list from the instance data."""
    rows = rows_in(table)
    lines = listing.read_text().splitlines()
    listed = names_of(lines)
    found = {
        file: selected(listed, rows, subset) for file, subset in SUBSETS.items()
    }
    kept = [name for names in found.values() for name in names]
    optima = {name: optimum_of(rows[name]) for name in kept}
    listing.write_text("\n".join(updated(lines, optima)) + "\n")
    for file, names in found.items():
        text = "\n".join([*SUBSETS[file].header, *names]) + "\n"
        (folder / file).write_text(text)
    return found


def arguments(argv=None):
    """The command line."""
    parser = argparse.ArgumentParser()
    parser.add_argument("--csv", type=Path, required=True)
    parser.add_argument("--list", type=Path, required=True)
    parser.add_argument("--subsets", type=Path, required=True)
    return parser.parse_args(argv)


def main():
    """Regenerate the subsets and report their sizes."""
    given = arguments()
    found = regenerate(given.csv, given.list, given.subsets)
    for file, names in found.items():
        print(f"{len(names)} instances in {given.subsets / file}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
