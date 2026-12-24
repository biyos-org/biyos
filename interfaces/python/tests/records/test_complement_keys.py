import re

import pytest

import biyos
from biyos import Operator
from biyos._model.postfix import postfix
from refusal import refusal

NAN = float("nan")
STALE = "the variable predates a deletion from its model"

KEYS = {
    "expressions": lambda x, f: (x[0] + 2 * x[1], x[0] * x[1] - 1),
    "variable": lambda x, f: (x[2], biyos.exp(x[0]) + x[1]),
    "function": lambda x, f: (f[0], x[1] * x[1] + 3),
    "partner": lambda x, f: (x[0] - x[1], f[0]),
    "many": lambda x, f: ([x[0], x[1] + 1], [x[2] * x[0], x[1]]),
    "mixed": lambda x, f: ([x[2] * x[0], x[1]], [x[0], x[1] + 1]),
    "functions": lambda x, f: ([f[0], f[0]], [x[2] * x[0], x[1]]),
    "broadcast": lambda x, f: ([x[0], x[1]], x[1] + x[2]),
    "broadcast function": lambda x, f: ([x[0], x[2]], f[0]),
}

REFUSED = {
    "fun1 entry": (
        lambda m: ([m.x[0], "a"], m.x[1] + 1),
        TypeError,
        "fun1[1] is str, not an expression",
    ),
    "fun2 entry": (
        lambda m: (m.x[0] + 1, [m.x[1], "a"]),
        TypeError,
        "fun2[1] is str, not an expression",
    ),
    "fun2 length": (
        lambda m: ([m.x[0], m.x[1]], [m.x[2] + 1]),
        ValueError,
        "fun2 has length 1, not 2",
    ),
    "fun2 not one": (
        lambda m: (m.x[0] + 1, [m.x[1] + 1]),
        TypeError,
        "fun2 must be one value, not list",
    ),
    "fun1 other model": (
        lambda m: (m.x[0] + m.y[0], m.x[1]),
        ValueError,
        "expr is a variable of another model",
    ),
    "fun2 other model": (
        lambda m: ([m.x[0]], [m.x[1] * m.y[0]]),
        ValueError,
        "expr is a variable of another model",
    ),
    "fun1 stale": (
        lambda m: (m.stale + 1, m.x[1]),
        ValueError,
        STALE,
    ),
    "fun2 stale": (
        lambda m: (m.x[1], m.stale * 2),
        ValueError,
        STALE,
    ),
    "fun2 function of another model": (
        lambda m: (m.x[0] + 1, m.g[0]),
        ValueError,
        "fun2 is a function of another model",
    ),
    "lb": (
        lambda m: (m.x[0] + 1, m.x[1] * 2, "0"),
        TypeError,
        "lb must be a number, not str",
    ),
    "ub length": (
        lambda m: ([m.x[0], m.x[1]], m.x[2] + 1, 0.0, [1.0] * 3),
        ValueError,
        "ub has length 3, not 2",
    ),
    "fun1 condition": (
        lambda m: ((m.x[0] <= 1) | (m.x[1] >= 2), m.x[1]),
        TypeError,
        "fun1 must be an int, not Condition",
    ),
    "fun2 comparison": (
        lambda m: (m.x[0] + 1, m.x[1] <= 1),
        TypeError,
        "fun2 must be an int, not Comparison",
    ),
    "fun1 mixed": (
        lambda m: ([m.f[0], m.x[0]], m.x[1] + 1),
        TypeError,
        "an entry of fun1 is a variable, not a function",
    ),
    "fun2 mixed": (
        lambda m: ([m.x[0], m.x[1]], [m.x[1] + 1, m.f[0]]),
        TypeError,
        "fun2[1] is Function, not an expression",
    ),
    "fun2 block": (
        lambda m: ([m.f[0]] * 3, m.x),
        TypeError,
        "fun2 is a block of variables, not functions",
    ),
    "fun1 none": (
        lambda m: (None, m.x[1] + 1),
        TypeError,
        "fun1 must be an int, not NoneType",
    ),
    "fun2 none": (
        lambda m: ([m.x[0], m.x[1]], None),
        TypeError,
        "fun2 must be an int, not NoneType",
    ),
    "fun1 and fun2": (
        lambda m: ("a", [m.x[0] + 1, "b"]),
        TypeError,
        "fun1 must be an int, not str",
    ),
}

UNKNOWN = {
    "fun1 added": (lambda m: (1, m.x[0] + m.x[1]), 1),
    "fun2 added": (lambda m: (m.x[0] + m.x[1], 1), 1),
    "both added": (lambda m: ([1, 2], [m.x[0], m.x[1] * 2]), 1),
    "fun1 negative": (lambda m: (-1, m.x[0] * m.x[1]), -1),
    "fun1 past": (lambda m: (5, m.x[0]), 5),
    "fun2 negative": (lambda m: ([m.x[0] + 1], [-1]), -1),
    "fun2 past": (lambda m: ([m.x[0], m.x[1]], 5), 5),
    "fun1 shifting": (lambda m: (Shifting(), m.x[0] + m.x[1]), 1),
    "fun1 shifting entry": (lambda m: ([0, Shifting()], m.x[0] * 2), 1),
    "fun2 shifting": (lambda m: (m.x[0] * m.x[1], Shifting()), 1),
    "fun2 shifting entry": (lambda m: ([m.x[0], m.x[1]], [0, Shifting()]), 1),
}


class Shifting:
    def __init__(self):
        self.value = 1

    def __index__(self):
        value, self.value = self.value, 0
        return value


class Pieces:
    def __init__(self, env, model):
        self.stale = model.addvar(1)[0]
        model.delvar([self.stale])
        self.x = model.addvar(3)
        self.f = model.addfun(1)
        self.other = biyos.Model(env)
        self.y = self.other.addvar(1)
        self.g = self.other.addfun(1)


@pytest.fixture
def env():
    with biyos.Env() as env:
        yield env


@pytest.fixture
def model(env):
    with biyos.Model(env) as model:
        yield model


@pytest.fixture
def pieces(env, model):
    found = Pieces(env, model)
    yield found
    found.other.close()


def content(model, fun):
    _, var, coef = model.getrlinterm([fun])
    _, var1, var2, quad = model.getquadterm([fun])
    linear = (var.indices(), coef)
    quadratic = (var1.indices(), var2.indices(), quad)
    return model.getcst(fun), linear, quadratic, model.getexpr([fun])


def read(model):
    bounded, partners, lower, upper = model.getccon()
    pairs = [
        (content(model, f1), content(model, f2))
        for f1, f2 in zip(bounded, partners)
    ]
    return pairs, lower, upper


def as_given(model, key):
    return key


def held(model, key):
    if isinstance(key, list):
        return [held(model, item) for item in key]
    if isinstance(key, (biyos.Expression, biyos.Variable)):
        fun = model.addfun()
        model.attachexpr(fun, model.addexpr(*postfix(model, [key], {}))[0])
        return fun
    return key


def complements(env, keys, convert):
    with biyos.Model(env) as model:
        x = model.addvar(3)
        f = model.addfun(1)
        model.addlinterm(f[0], [0, 2], [1.0, -1.0])
        fun1, fun2 = keys(x, f)
        model.addccon(convert(model, fun1), convert(model, fun2), -1.0, 2.0)
        return read(model)


def sizes(model):
    return model.getnfun(), model.getnexpr(), model.getnccon()


@pytest.mark.parametrize("keys", KEYS.values(), ids=KEYS.keys())
def test_read(env, keys):
    found = complements(env, keys, as_given)
    assert found == complements(env, keys, held)


def test_one(model):
    x = model.addvar(2)
    c = model.addccon(x[0], x[0] + x[1])
    many = model.addccon([x[0]], [x[0] + x[1]])
    assert type(c) is biyos.Complement
    assert type(many) is biyos.Complements
    assert model.getnfun() == 4


def test_broadcast(model):
    x = model.addvar(2)
    model.addccon([x[0], x[1]], x[0] + x[1])
    assert model.getccon()[1].indices() == [2, 2]


@pytest.mark.parametrize("case", REFUSED.values(), ids=REFUSED.keys())
def test_refused(model, pieces, case):
    arguments, error, message = case
    before = sizes(model)
    with pytest.raises(error, match=f"^{re.escape(message)}$"):
        model.addccon(*arguments(pieces))
    assert sizes(model) == before


@pytest.mark.parametrize("case", UNKNOWN.values(), ids=UNKNOWN.keys())
def test_unknown(model, pieces, case):
    arguments, fun = case
    before = sizes(model)
    message = refusal(model.addccon, *arguments(pieces))
    assert sizes(model) == before
    assert message == f"invalid argument: function {fun}: unknown"


@pytest.mark.parametrize("fun2", ["expression", "variable"])
def test_empty(model, pieces, fun2):
    x = pieces.x
    key = {"expression": x[0] + x[1], "variable": x[0]}[fun2]
    before = sizes(model)
    found = model.addccon([], key)
    assert type(found) is biyos.Complements
    assert len(found) == 0
    assert sizes(model) == before


def test_library_refused(model):
    x = model.addvar(3)
    message = refusal(model.addccon, x[0] + x[1], x[2] * 2, NAN)
    assert message == "invalid argument: complement 0: lower bound is NaN"
    assert (model.getnfun(), model.getnccon()) == (2, 0)


def test_shared(model):
    x = model.addvar(3)
    s = biyos.exp(x[0] * x[1])
    model.addccon(s + x[2], 2 * s)
    code = model.getexpr()[1]
    assert code.count(Operator.KEEP) == 1
    assert code.count(Operator.REFERENCE) == 1
