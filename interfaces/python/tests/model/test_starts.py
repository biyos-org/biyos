import math

import pytest

import biyos
from refusal import refusal


@pytest.fixture
def model():
    with biyos.Env() as env, biyos.Model(env) as model:
        yield model


def test_variables(model):
    x = model.addvar(3)
    assert model.getvarstart(x) == [None, None, None]
    model.setvarstart(x[1:], [2.5, -1.0])
    model.setvarstart(x[0], 0.5)
    assert model.getvarstart(x) == [0.5, 2.5, -1.0]
    model.delvarstart([2, 0])
    assert model.getvarstart(x) == [None, 2.5, None]
    model.setvarstart(x, None)
    assert model.getvarstart(1) == 2.5


def test_multipliers(model):
    f = model.addfun(2)
    c = model.addcon(f)
    model.setconmulstart(c, -3.0)
    assert model.getconmulstart(c) == [-3.0, -3.0]
    model.delconmulstart(c[0])
    assert model.getconmulstart(c) == [None, -3.0]
    model.delcon(c[0])
    assert model.getconmulstart(range(1)) == [-3.0]


def test_bound_multipliers(model):
    x = model.addvar(3)
    model.setvarstart(x, 1.0)
    model.setvarmulstart([0, 2], [2.0, -0.5])
    assert model.getvarmulstart(x) == [2.0, None, -0.5]
    assert model.getvarstart(x) == [1.0, 1.0, 1.0]
    model.delvarmulstart(x[0])
    assert model.getvarmulstart(x) == [None, None, -0.5]
    model.delvar(x[1])
    assert model.getvarmulstart(range(2)) == [None, -0.5]
    assert refusal(model.setvarmulstart, 1, math.inf).endswith(
        "variable 1: multiplier start is infinity"
    )


def test_copy(model):
    x = model.addvar(2)
    model.setvarstart(x, [1.0, -0.0])
    copy = model.copy()
    found = copy.getvarstart(x.on(copy))
    assert found == [1.0, 0.0]
    assert math.copysign(1.0, found[1]) == -1.0


def test_refused(model):
    x = model.addvar(2)
    assert refusal(model.setvarstart, x[1], math.nan).endswith(
        "variable 1: start is NaN"
    )
    assert refusal(model.setvarstart, 2, 1.0).endswith("variable 2: unknown")
    assert model.getvarstart(x) == [None, None]
