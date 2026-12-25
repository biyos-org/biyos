from decimal import Decimal
from math import inf

PAGE = "options.qmd"
INFINITE = {inf: "∞", -inf: "−∞"}
PLAIN_FROM = 0.1
PLAIN_BELOW = 1e16
HEADER = ("Option", "Default", "Meaning")
RULE = ("-" * 28, "-" * 24, "-" * 48)
GROUPS = (
    ("General", ()),
    ("Limits", ("max",)),
    ("Tolerances", ("feastol", "inttol", "zerotol", "cmptol")),
    ("Stopping tests", ("stopping", "stattol", "compltol", "gaptol")),
    ("Presolve", ("presolve", "pre_", "prop_")),
    ("Interior point method", ("ipm_",)),
    ("Tree search", ("nodesel", "branchrule", "optgap")),
    ("Linear algebra", ("la_",)),
)


def number(value):
    if value in INFINITE:
        return INFINITE[value]
    if isinstance(value, int):
        return str(value)
    if value and not PLAIN_FROM <= abs(value) < PLAIN_BELOW:
        return format(Decimal(repr(value)), "e").replace("e+", "e")
    return str(int(value)) if value.is_integer() else repr(value)


def shown(option):
    if option.kind in ("int", "double"):
        return f"`{number(option.default)}`"
    if option.kind == "enum":
        return f"`{dict(option.values)[option.default]}`"
    if option.kind == "flags":
        return "`(0, 0)`"
    if option.kind == "bool":
        return f"`{str(option.default).lower()}`"
    return f"`{option.default}`" if option.default else "empty"


def part(item):
    macro, name, bit, default = item
    return f"`{name}` (`{macro}`, bit {bit}, {default})"


def accepted(option):
    if option.kind in ("int", "double"):
        return f"[{number(option.lower)}, {number(option.upper)}]"
    if option.kind == "enum":
        return ", ".join(
            f"`{name}` (`{macro}`)" for macro, name in option.values
        )
    if option.kind == "flags":
        return ", ".join(map(part, option.values))
    return ""


def history(option):
    found = [f"since {option.versions['since']}"]
    if "deprecated" in option.versions:
        found.append(f"deprecated in {option.versions['deprecated']}")
    if "retired" in option.versions:
        found.append(f"retired in {option.versions['retired']}")
    return found


def under(text):
    return f"[{text}]{{.under}}"


def named(option):
    facts = ", ".join([f"id {option.id}", *history(option)])
    name = f"[`{option.name}`]{{#opt-{option.name} .name}}"
    kind = f"[{option.kind}]{{.type}}"
    return " ".join([name, kind, under(f"`{option.macro}`"), under(facts)])


def meaning(option):
    values = accepted(option)
    return (
        f"{option.doc} {under('Accepts ' + values)}" if values else option.doc
    )


def row(cells):
    return "| " + " | ".join(cells) + " |"


def table(options):
    lines = [row(map(str.ljust, HEADER, map(len, RULE))), row(RULE)]
    lines += [row((named(o), shown(o), meaning(o))) for o in options]
    return "::: {.options}\n" + "\n".join(lines) + "\n:::"


def group_of(option):
    found = (t for t, starts in GROUPS if option.name.startswith(starts))
    return next(found, GROUPS[0][0])


def section(title, options):
    held = [option for option in options if group_of(option) == title]
    anchor = title.lower().replace(" ", "-")
    return f"## {title} {{#sec-option-{anchor}}}\n\n{table(held)}"


def page(options):
    filled = set(map(group_of, options))
    sections = [
        section(title, options) for title, _ in GROUPS if title in filled
    ]
    return "\n\n".join(sections) + "\n"


def targets(options, folder):
    page = f"{folder.as_posix()}/{PAGE}"
    return {o.name: f"{page}#opt-{o.name}" for o in options}
