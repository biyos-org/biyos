from dataclasses import dataclass, field
from enum import IntEnum
from math import inf
from typing import NamedTuple

HEADER = """\
#define BIYOS_OPT_SEED 1
#define BIYOS_OPT_MAXTIME 2
#define BIYOS_OPT_LEVEL 3
#define BIYOS_OPT_STEPS 4
#define BIYOS_OPT_PRESOLVE 5
#define BIYOS_OPT_REPRO 6

#define BIYOS_LVL_LOW 1
#define BIYOS_LVL_HIGH 2

#define BIYOS_STEPS_DUAL (UINT64_C(1) << 0)
#define BIYOS_STEPS_PROBE (UINT64_C(1) << 1)
#define BIYOS_STEPS_SCALE (UINT64_C(1) << 63)
"""


class Level(IntEnum):
    LOW = 1
    HIGH = 2


class Masks(NamedTuple):
    on: int
    off: int


@dataclass
class Spec:
    name: str
    doc: str
    default: object
    bounds: tuple = ()
    choices: list = field(default_factory=list)
    versions: tuple = ("0.1.0", None, None)
    replacement: str | None = None


SPECS = [
    Spec("seed", "Seed of every random choice.", 0, (0, 2147483647)),
    Spec(
        "maxtime",
        "Wall time limit in seconds.",
        inf,
        (0.0, inf),
        versions=("0.1.0", "0.2.0", None),
        replacement="seed",
    ),
    Spec(
        "level",
        "Effort.",
        Level.HIGH,
        choices=[(Level.LOW, "low"), (Level.HIGH, "high")],
    ),
    Spec(
        "steps",
        "Steps to take.",
        Masks(1, 2),
        choices=[(1, "dual"), (2, "probe"), (1 << 63, "scale")],
    ),
    Spec("presolve", "Simplify the model.", True),
    Spec("repro", "Reproducer file.", ""),
]


class Env:
    def __init__(self, specs=SPECS):
        self.specs = specs
        self.named = {spec.name: spec for spec in specs}

    def getnopt(self):
        return len(self.specs)

    def getoptname(self, opt):
        return self.specs[opt - 1].name

    def getoptdoc(self, name):
        return self.named[name].doc

    def getopt(self, name):
        default = self.named[name].default
        return Masks(0, 0) if isinstance(default, Masks) else default

    def getoptdflt(self, name):
        return self.named[name].default

    def getoptflgdflt(self, name):
        return self.named[name].default

    def getoptbnd(self, name):
        return self.named[name].bounds

    def getoptval(self, name):
        return self.named[name].choices

    def getoptflg(self, name):
        return self.named[name].choices

    def getoptver(self, name):
        return self.named[name].versions

    def getoptrepl(self, name):
        return self.named[name].replacement
