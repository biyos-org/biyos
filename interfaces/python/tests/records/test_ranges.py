from ctypes import addressof, sizeof
from functools import partial

import pytest

import biyos
from biyos import (
    ConeKind,
    ObjectiveSense,
    SpecialOrderedSetKind,
    VariableKind,
)
from biyos._capi import lib
from biyos._convert.numbers import c_index
from listed import indexed, listed
from refusal import refusal

PAIRS = [
    ("var", "varbnd", ([-1.0, -2.0], [1.0, 2.0])),
    ("var", "varknd", ([VariableKind.INTEGER, VariableKind.SEMIINTEGER],)),
    ("var", "vartol", ([0.1, 0.2], [0.3, 0.4])),
    ("var", "varstart", ([0.5, -0.5],)),
    ("var", "varmulstart", ([2.5, -2.5],)),
    ("fun", "cst", ([1.5, -2.5],)),
    ("con", "conbnd", ([-3.0, -4.0], [3.0, 4.0])),
    ("con", "contol", ([0.1, 0.2], [0.3, 0.4])),
    ("con", "conmulstart", ([1.5, -1.5],)),
    ("obj", "objsense", ([ObjectiveSense.MAXIMIZE, ObjectiveSense.MINIMIZE],)),
    ("obj", "objprio", ([3, 4],)),
    ("obj", "objcoef", ([2.0, 3.0],)),
    ("obj", "objtol", ([0.1, 0.2], [0.3, 0.4])),
    ("var", "varname", (["a", "b"],)),
    ("fun", "funname", (["c", "d"],)),
    ("con", "conname", (["e", "f"],)),
    ("obj", "objname", (["g", "h"],)),
    ("ind", "indbnd", ([-5.0, -6.0], [5.0, 6.0])),
    ("ind", "indvar", ([5, 6], [0, 1])),
    ("ind", "indname", (["i", "j"],)),
    ("sos", "sosname", (["i", "j"],)),
    ("cone", "conetol", ([0.1, 0.2], [0.3, 0.4])),
    ("cone", "conename", (["i", "j"],)),
    ("ccon", "cconbnd", ([-5.0, -6.0], [5.0, 6.0])),
    ("ccon", "ccontol", ([0.1, 0.2], [0.3, 0.4])),
    ("ccon", "cconname", (["i", "j"],)),
]

SPREAD = {
    "var": ("setvarbnd", [-1.0, -2.0, -3.0, -4.0], [1.0, 2.0, 3.0, 4.0]),
    "con": ("setconbnd", [-5.0, -6.0, -7.0, -8.0], [5.0, 6.0, 7.0, 8.0]),
    "obj": ("setobjprio", [5, 6, 7, 8]),
    "ind": ("setindbnd", [-1.0, -2.0, -3.0, -4.0], [1.0, 2.0, 3.0, 4.0]),
    "ccon": ("setcconbnd", [-1.0, -2.0, -3.0, -4.0], [1.0, 2.0, 3.0, 4.0]),
}

CONES = [ConeKind.NONNEGATIVE] * 4
SOSS = [SpecialOrderedSetKind.ONE] * 4

FORMS = {
    "block": "rg",
    "range": "rg",
    "list": "sp",
    "stepped": "sp",
    "view": "sp",
    "slice": "sp",
}

RECORDS = {
    "stepped": [1, 3],
    "view": [3, 1],
    "slice": [2, 1],
}

OFFSETS = {
    "view": 0,
    "slice": 1,
}

FAMILIES = ["var", "fun", "con", "obj", "ind", "sos", "cone", "ccon"]

BUFFERED = {
    "setvarbnd": ([0.0, 0.0], [1.0, 1.0]),
    "getvarbnd": (),
    "delvarname": (),
}


@pytest.fixture
def env():
    with biyos.Env() as env:
        yield env


@pytest.fixture
def blocks(env):
    with biyos.Model(env) as model:
        found = {
            "var": model.addvar(4),
            "fun": model.addfun(4),
            "con": model.addcon([0] * 4),
            "obj": model.addobj([0] * 4),
            "ind": model.addind(add_switches(model), [1] * 4, [0] * 4),
            "sos": model.addsos(SOSS, [0] * 4, []),
            "cone": model.addcone(CONES, [1] * 4, range(4)),
            "ccon": model.addccon([0] * 4, [0] * 4),
        }
        yield model, found


def add_switches(model):
    return model.addvar(4, [VariableKind.BINARY] * 4)


def traced(seen, name, function, *arguments):
    seen.append(name)
    return function(*arguments)


def trace(monkeypatch, seen, call):
    for form in ("sp", "rg"):
        name = f"BIYOS_{call}{form}"
        spy = partial(traced, seen, form, getattr(lib, name))
        monkeypatch.setattr(lib, name, spy)


def kept(passed, function, *arguments):
    passed.append(arguments[2])
    return function(*arguments)


def selection(block, kind):
    if kind == "view":
        return listed(block._model, type(block), [3, 1])
    if kind == "slice":
        return listed(block._model, type(block), [0, 2, 1, 3])[1:3]
    if kind == "block":
        return block[1:3]
    if kind == "range":
        return range(1, 3)
    if kind == "list":
        return [1, 2]
    return range(1, 4, 2)


def read(model, call, idx):
    found = getattr(model, f"get{call}")(idx)
    return indexed(found) if isinstance(found, tuple) else (found,)


def records(kind):
    return RECORDS.get(kind, [1, 2])


@pytest.mark.parametrize("family, call, values", PAIRS)
@pytest.mark.parametrize("kind", FORMS)
def test_forms(blocks, monkeypatch, family, call, values, kind):
    model, found = blocks
    idx = selection(found[family], kind)
    seen = []
    trace(monkeypatch, seen, f"set{call}")
    trace(monkeypatch, seen, f"get{call}")
    getattr(model, f"set{call}")(idx, *values)
    assert read(model, call, idx) == values
    assert seen == [FORMS[kind]] * 2
    assert read(model, call, records(kind)) == values


@pytest.mark.parametrize("family", FAMILIES)
@pytest.mark.parametrize("kind", FORMS)
def test_delete(blocks, monkeypatch, family, kind):
    model, found = blocks
    getattr(model, f"set{family}name")(range(4), ["w", "x", "y", "z"])
    seen = []
    trace(monkeypatch, seen, f"del{family}name")
    getattr(model, f"del{family}name")(selection(found[family], kind))
    left = getattr(model, f"get{family}name")(range(4))
    assert left.count(None) == 2
    assert [left[k] for k in records(kind)] == [None, None]
    assert seen == [FORMS[kind]]


@pytest.mark.parametrize("family", ["var", "con", "cone", "ccon"])
@pytest.mark.parametrize("kind", FORMS)
def test_deltol(blocks, monkeypatch, family, kind):
    model, found = blocks
    getattr(model, f"set{family}tol")(range(4), [0.5] * 4, [0.25] * 4)
    seen = []
    trace(monkeypatch, seen, f"del{family}tol")
    getattr(model, f"del{family}tol")(selection(found[family], kind))
    atol, rtol = getattr(model, f"get{family}tol")(range(4))
    assert atol.count(None) == 2
    assert [rtol[k] for k in records(kind)] == [None, None]
    assert seen == [FORMS[kind]]


@pytest.mark.parametrize("family", SPREAD)
@pytest.mark.parametrize("kind", FORMS)
def test_readers(blocks, monkeypatch, family, kind):
    model, found = blocks
    setter, *values = SPREAD[family]
    getattr(model, setter)(range(4), *values)
    every = getattr(model, f"get{family}")()
    seen = []
    trace(monkeypatch, seen, f"get{family}")
    got = getattr(model, f"get{family}")(selection(found[family], kind))
    picked = tuple([column[k] for k in records(kind)] for column in every)
    assert indexed(got) == indexed(picked)
    assert seen == [FORMS[kind]]


def test_refused(blocks):
    model, _ = blocks
    before = model.getvarbnd(range(4))
    message = refusal(model.setvarbnd, range(7, 9), [0.0] * 2, [1.0] * 2)
    assert message == "invalid argument: variable 8: unknown"
    message = refusal(model.getvarbnd, range(9, 9))
    assert message == "invalid argument: variable 9: unknown"
    message = refusal(model.setobjprio, range(-1, 1), [0, 0])
    assert message == "invalid argument: objective -1: unknown"
    assert model.getvarbnd(range(4)) == before
    assert model.getvarbnd(range(4, 4)) == ([], [])


def test_start(blocks):
    model, _ = blocks
    with pytest.raises(OverflowError, match="the start of var: 1099511627776"):
        model.getvarknd(range(2**40, 2**40 + 1))


@pytest.mark.parametrize(
    "family", ["var", "con", "obj", "ind", "sos", "cone", "ccon"]
)
@pytest.mark.parametrize("kind", OFFSETS)
def test_records(blocks, monkeypatch, family, kind):
    model, found = blocks
    copy = model.copy()
    seen = []
    trace(monkeypatch, seen, f"del{family}")
    deleted = getattr(model, f"del{family}")(selection(found[family], kind))
    assert deleted == getattr(copy, f"del{family}")(records(kind))
    assert seen == ["sp"] * 2
    copy.close()


@pytest.mark.parametrize("call", BUFFERED)
@pytest.mark.parametrize("kind", OFFSETS)
def test_buffer(blocks, monkeypatch, call, kind):
    model, found = blocks
    idx = selection(found["var"], kind)
    passed = []
    name = f"BIYOS_{call}sp"
    spy = partial(kept, passed, getattr(lib, name))
    monkeypatch.setattr(lib, name, spy)
    getattr(model, call)(idx, *BUFFERED[call])
    start, _ = idx._idx.obj.buffer_info()
    assert len(passed) == 1
    assert addressof(passed[0]) == start + OFFSETS[kind] * sizeof(c_index)
