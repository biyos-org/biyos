import re
from dataclasses import dataclass, field
from enum import IntEnum

OPTION = re.compile(r"^#define (BIYOS_OPT_\w+) (\d+)$", re.M)
VALUE = re.compile(r"^#define (BIYOS_\w+) (\d+)$", re.M)
BIT = re.compile(r"^#define (BIYOS_\w+) \(UINT64_C\(1\) << (\d+)\)$", re.M)
KINDS = (
    (bool, "bool"),
    (IntEnum, "enum"),
    (int, "int"),
    (float, "double"),
    (str, "string"),
    (tuple, "flags"),
)
VERSIONS = ("since", "deprecated", "retired")


@dataclass
class Option:
    name: str
    macro: str
    id: int
    kind: str
    doc: str
    default: object = None
    lower: object = None
    upper: object = None
    values: list = field(default_factory=list)
    versions: dict = field(default_factory=dict)
    replacement: str | None = None


@dataclass
class Macros:
    options: dict
    values: dict
    parts: dict


def table(pattern, header, number):
    found = {}
    for macro, text in pattern.findall(header):
        found.setdefault(number(text), []).append(macro)
    return found


def mask(bit):
    return 1 << int(bit)


def macros_of(header):
    return Macros(
        options=table(OPTION, header, int),
        values=table(VALUE, header, int),
        parts=table(BIT, header, mask),
    )


def one(found, what):
    if len(found) != 1:
        raise ValueError(f"{len(found)} macros in the header define {what}")
    return found[0]


def named(macros, number, name):
    suffix = f"_{name.upper()}"
    found = [
        macro for macro in macros.get(number, []) if macro.endswith(suffix)
    ]
    return one(found, f"{name} as {number}")


def kind_of(value):
    return next(kind for held, kind in KINDS if isinstance(value, held))


def plain(env, name, macros):
    return {"default": env.getoptdflt(name)}


def ranged(env, name, macros):
    lower, upper = env.getoptbnd(name)
    return {"default": env.getoptdflt(name), "lower": lower, "upper": upper}


def enum(env, name, macros):
    pairs = env.getoptval(name)
    found = {n: named(macros.values, n, label) for n, label in pairs}
    values = [(found[n], label) for n, label in pairs]
    return {"default": found[env.getoptdflt(name)], "values": values}


def part_default(bit, masks):
    if bit & masks.on:
        return "on"
    if bit & masks.off:
        return "off"
    return "automatic"


def part(bit, label, masks, macros):
    macro = named(macros.parts, bit, label)
    return macro, label, bit.bit_length() - 1, part_default(bit, masks)


def flags(env, name, macros):
    masks = env.getoptflgdflt(name)
    found = env.getoptflg(name)
    values = [part(bit, label, masks, macros) for bit, label in found]
    return {"values": values}


READERS = {
    "bool": plain,
    "int": ranged,
    "double": ranged,
    "string": plain,
    "enum": enum,
    "flags": flags,
}


def option_of(env, opt, macros):
    name = env.getoptname(opt)
    kind = kind_of(env.getopt(name))
    versions = zip(VERSIONS, env.getoptver(name))
    return Option(
        name=name,
        macro=one(macros.options.get(opt, []), f"option {opt}"),
        id=opt,
        kind=kind,
        doc=env.getoptdoc(name),
        versions={key: text for key, text in versions if text},
        replacement=env.getoptrepl(name),
        **READERS[kind](env, name, macros),
    )


def read(env, header):
    macros = macros_of(header)
    ids = range(1, env.getnopt() + 1)
    return [option_of(env, opt, macros) for opt in ids]
