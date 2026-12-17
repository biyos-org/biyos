import re

BASES = {
    "void": "Cvoid",
    "char": "Cchar",
    "int": "Cint",
    "double": "Cdouble",
    "size_t": "Csize_t",
    "int32_t": "Int32",
    "int64_t": "Int64",
    "uint64_t": "UInt64",
}
KEYWORDS = {
    "baremodule",
    "begin",
    "break",
    "catch",
    "const",
    "continue",
    "do",
    "else",
    "elseif",
    "end",
    "export",
    "false",
    "finally",
    "for",
    "function",
    "global",
    "if",
    "import",
    "let",
    "local",
    "macro",
    "module",
    "quote",
    "return",
    "struct",
    "true",
    "try",
    "using",
    "while",
}
OWN = re.compile(r"BIYOS_\w+")
NAMED = re.compile(r"(.*?)(\w+)")
POINTER = re.compile(r".*\(\*(\w+)\)\(.*\)")
INTEGER = re.compile(r"\(?(-?\d+)\)?")
FLAG = re.compile(r"\(UINT64_C\((\d+)\) << (\d+)\)")
SPECIAL = {"INFINITY": "Inf"}
STRING = "Cstring"
OPAQUE = "Cvoid"
CALLBACK = "Ptr{Cvoid}"
INDENT = " " * 4


def flat(text):
    return " ".join(text.replace("*", " * ").split())


def pointer(name, depth):
    for _ in range(depth):
        name = f"Ptr{{{name}}}"
    return name


def base_type(name):
    if OWN.fullmatch(name):
        return name
    if name not in BASES:
        raise ValueError(f"no Julia type for C type {name}")
    return BASES[name]


def julia_type(c_type):
    words = flat(c_type).split()
    depth = words.count("*")
    names = [word for word in words if word not in ("const", "*")]
    if len(names) != 1:
        raise ValueError(f"no Julia type for C type {c_type}")
    if names[0] == "char" and "const" in words and depth:
        return pointer(STRING, depth - 1)
    return pointer(base_type(names[0]), depth)


def julia_name(name):
    return f'var"{name}"' if name in KEYWORDS else name


def declared(text):
    match = NAMED.fullmatch(flat(text))
    if not match or not match.group(1).strip():
        raise ValueError(f"no name in {text}")
    return julia_type(match.group(1)), julia_name(match.group(2))


def callback(text):
    match = POINTER.fullmatch("".join(text.split()).removesuffix(";"))
    return match.group(1) if match else None


def field(text):
    name = callback(text)
    if name:
        return CALLBACK, julia_name(name)
    return declared(text)


def fields(body):
    pieces = [piece.strip() for piece in body.split(";")]
    return [field(piece) for piece in pieces if piece]


def parameters(text):
    inside = text[text.index("(") + 1 : text.rindex(")")].strip()
    if inside in ("", "void"):
        return []
    return [declared(piece) for piece in inside.split(",")]


def macro(name, text):
    if text in SPECIAL:
        return f"const {name} = {SPECIAL[text]}"
    integer = INTEGER.fullmatch(text)
    if integer:
        return f"const {name} = {integer.group(1)}"
    flag = FLAG.fullmatch(text)
    if flag:
        value, shift = flag.groups()
        return f"const {name} = UInt64({value}) << {shift}"
    raise ValueError(f"no Julia constant for {name} {text}")


def structure(name, text):
    body = text[text.index("{") + 1 : text.rindex("}")]
    lines = [f"{INDENT}{own}::{kind}" for kind, own in fields(body)]
    return "\n".join([f"struct {name}", *lines, "end"])


def alias(name, text):
    flattened = flat(text)
    if flattened == f"typedef struct {name} {name};":
        return f"const {name} = {OPAQUE}"
    if callback(text) == name:
        return f"const {name} = {CALLBACK}"
    kind = flattened.removeprefix("typedef ").removesuffix(f" {name};")
    return f"const {name} = {julia_type(kind)}"


def tuple_of(kinds):
    if len(kinds) == 1:
        return f"({kinds[0]},)"
    return "(" + ", ".join(kinds) + ")"


def function(name, text):
    head = flat(text[: text.index("(")])
    result = julia_type(head.removesuffix(name))
    given = parameters(text)
    kinds = [kind for kind, _ in given]
    names = [own for _, own in given]
    inner = INDENT * 2
    lines = [
        f"function {name}({', '.join(names)})",
        f"{INDENT}return ccall(",
        f"{inner}(:{name}, libbiyos),",
        f"{inner}{result},",
        f"{inner}{tuple_of(kinds)},",
        *(f"{inner}{own}," for own in names),
        f"{INDENT})",
        "end",
    ]
    return "\n".join(lines)
