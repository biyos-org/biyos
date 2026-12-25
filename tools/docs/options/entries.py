from decimal import Decimal
from math import inf

PAGE = "options.qmd"
INFINITE = {inf: "∞", -inf: "−∞"}
PLAIN_FROM = 0.1
PLAIN_BELOW = 1e16
HEADER = ("Macro", "Id", "Kind", "Default", "Accepts")
RULE = ("-" * 37, "-" * 3 + ":", "-" * 11, "-" * 37, "-" * 37)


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
    if option.kind == "flags":
        return "`(0, 0)`"
    if option.kind == "bool":
        return f"`{str(option.default).lower()}`"
    return f"`{option.default}`" if option.default else "empty"


def whole(macro):
    return f"[`{macro}`]{{.unbroken}}"


def part(item):
    macro, name, bit, default = item
    return f"{whole(macro)} ({name}, bit {bit}, {default})"


def accepted(option):
    if option.kind in ("int", "double"):
        return f"[{number(option.lower)}, {number(option.upper)}]"
    if option.kind == "enum":
        values = option.values
        return ", ".join(f"{whole(macro)} ({name})" for macro, name in values)
    if option.kind == "flags":
        return ", ".join(map(part, option.values))
    return {"bool": "`true`, `false`", "string": "any string"}[option.kind]


def history(option):
    found = [f"[Since {option.versions['since']}]{{.since}}"]
    if "deprecated" in option.versions:
        found.append(f"deprecated in {option.versions['deprecated']}")
    if "retired" in option.versions:
        found.append(f"retired in {option.versions['retired']}")
    return found


def facts(option):
    cells = (
        f"[`{option.macro}`]{{.name}}",
        f"[{option.id}]{{.value}}",
        option.kind,
        f"[{shown(option)}]{{.unbroken}}",
        accepted(option),
    )
    return "\n".join(
        [
            "| " + " | ".join(map(str.ljust, HEADER, map(len, RULE))) + " |",
            "| " + " | ".join(RULE) + " |",
            "| " + " | ".join(cells) + " |",
        ]
    )


def entry(option):
    title = f"## `{option.name}` {{#opt-{option.name} .api .unnumbered}}"
    meta = " · ".join(history(option))
    body = [option.doc, f"::: {{.facts}}\n{facts(option)}\n:::"]
    body.append("::: {.meta}\n" + meta + "\n:::")
    return title + "\n\n::: {.entry}\n\n" + "\n\n".join(body) + "\n\n:::"


def targets(options, folder):
    page = f"{folder.as_posix()}/{PAGE}"
    return {o.name: f"{page}#opt-{o.name}" for o in options}
