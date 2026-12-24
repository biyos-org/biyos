"""Regenerate the continuous MINLPLib subset from the site's instance data.

Run by hand on a downloaded ``instancedata.csv``::

    python3 -I tools/bench/minlplib.py --csv instancedata.csv \\
        --list bench/lists/minlplib.txt \\
        --subset bench/lists/subsets/minlplib-nlp.txt

The subset holds the instances of the list with no binary or integer
variable, one name a line. The list keeps every URL and hash; the script
only sets the ``opt=`` field of each subset instance with a known optimum,
and drops it everywhere else.
"""

import argparse
import csv
import math
import sys
from pathlib import Path

DISCRETE = ("nbinvars", "nintvars")
SOLVED = 1e-6
OPTIMUM = "opt="
HEADER = (
    "# The MINLPLib instances of minlplib.txt with no binary or integer",
    "# variable, from the site's instancedata.csv.",
    "# Written by tools/bench/minlplib.py.",
)


def continuous(row):
    """Whether a row of the instance data has no discrete variable."""
    return all(row[column] == "0" for column in DISCRETE)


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


def selected(names, rows):
    """The names whose row is continuous, in list order."""
    return [name for name in names if name in rows and continuous(rows[name])]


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


def regenerate(table, listing, subset):
    """Write the subset and the optima of the list from the instance data."""
    rows = rows_in(table)
    lines = listing.read_text().splitlines()
    names = selected(names_of(lines), rows)
    optima = {name: optimum_of(rows[name]) for name in names}
    listing.write_text("\n".join(updated(lines, optima)) + "\n")
    subset.write_text("\n".join([*HEADER, *names]) + "\n")
    return names


def arguments(argv=None):
    """The command line."""
    parser = argparse.ArgumentParser()
    parser.add_argument("--csv", type=Path, required=True)
    parser.add_argument("--list", type=Path, required=True)
    parser.add_argument("--subset", type=Path, required=True)
    return parser.parse_args(argv)


def main():
    """Regenerate the subset and report its size."""
    given = arguments()
    names = regenerate(given.csv, given.list, given.subset)
    print(f"{len(names)} instances in {given.subset}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
