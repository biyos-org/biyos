import copy
import gc
import math
from functools import partial

import pytest

import biyos
from biyos import (
    Claim,
    Criterion,
    CriterionKind,
    EventKind,
    EventLevel,
    Fit,
    ObjectiveSense,
    ResultStatus,
    Termination,
    VariableKind,
    Verdict,
)
from biyos._capi import OK, lib
from listed import indexed
from refusal import refusal

NOTSUP = -201
CALLBACK = -300
TOLERANCE = 1e-5
TESTS = {
    "feasibility": (CriterionKind.CONVERGENCE, Verdict.PASSED),
    "stationarity": (CriterionKind.CONVERGENCE, Verdict.PASSED),
    "complementarity": (CriterionKind.CONVERGENCE, Verdict.PASSED),
    "certificate": (CriterionKind.DETECTION, Verdict.SKIPPED),
    "iterations": (CriterionKind.LIMIT, Verdict.FAILED),
    "deadline": (CriterionKind.LIMIT, Verdict.FAILED),
}
UNKNOWN_VARIABLE = "invalid argument: variable 2: unknown"


@pytest.fixture
def env():
    with biyos.Env() as env:
        yield env


@pytest.fixture
def model(env):
    with biyos.Model(env) as model:
        yield model


def qp(model):
    x = model.addvar(2, lb=[0.0, 0.0])
    model.addobj(5 - 2 * x[0] - 4 * x[1] + x[0] * x[0] + x[1] * x[1])
    row = model.addcon(x[0] + x[1], ub=2.0)
    return x, row


def nlp(model):
    x = model.addvar(2)
    model.addobj(biyos.exp(x[0]) + biyos.exp(x[1]) - 2 * x[0] - 4 * x[1])
    row = model.addcon(x[0] + x[1], ub=1.0)
    return x, row


def near(found, expected):
    return found == pytest.approx(expected, abs=TOLERANCE)


def raising(req, out, data):
    raise ValueError("not here")


def knapsack(model, lb=-math.inf):
    x = model.addvar(
        3,
        [VariableKind.INTEGER, VariableKind.BINARY, VariableKind.CONTINUOUS],
        lb=[0.0, 0.0, 0.0],
        ub=[4.0, 1.0, 2.0],
    )
    value = 5 * x[0] + 4 * x[1] + x[2]
    model.addobj(value, sense=ObjectiveSense.MAXIMIZE)
    model.addcon(6 * x[0] + 4 * x[1] + 2 * x[2], lb=lb, ub=21.0)
    return x


def scaled(x, y):
    return 4 * x * x + 2 * x * y + (-y) ** 2 - x - y


def grouped(x, y):
    return 4 * (x * x) + 2 * (x * y) + y * y - x - y


def interrupt(env, event):
    env.interrupt()


def freed(statuses, function, handle):
    statuses.append(function(handle))
    return statuses[-1]


def test_qp(model):
    x, row = qp(model)
    with model.solve() as res:
        assert res.gettrm() == Termination.OPTIMAL
        assert res.getprim() == ResultStatus.FEASIBLE
        assert res.getdual() == ResultStatus.FEASIBLE
        assert res.getclm() == Claim.GLOBAL
        assert near(res.getobj(), 0.5)
        assert near(res.getx(x), [0.5, 1.5])
        assert near(res.getconmul(row), -1.0)
        assert near(res.getvarmul(x), [0.0, 0.0])
        assert res.getfit() == Fit.NONE


def test_nlp(model):
    x, row = nlp(model)
    y = math.sqrt(1.0 + math.e) - 3.0
    point = [math.log(2.0 + y), math.log(4.0 + y)]
    objective = sum(map(math.exp, point)) - 2 * point[0] - 4 * point[1]
    with model.solve() as res:
        assert res.gettrm() == Termination.LOCAL
        assert res.getclm() == Claim.LOCAL
        assert near(res.getobj(), objective)
        assert near(res.getx(x), point)
        assert near(res.getconmul(row), y)


def test_complement(model):
    x = model.addvar(2)
    model.addobj((x[0] - 3) ** 2 + x[1] * x[1])
    model.addccon(x[0] - 1, x[1] - x[0])
    with model.solve() as res:
        assert res.gettrm() in (Termination.LOCAL, Termination.OPTIMAL)
        assert res.getclm() in (Claim.LOCAL, Claim.GLOBAL)
        assert near(res.getobj(), 4.5)
        assert near(res.getx(x), [1.5, 1.5])


def test_bound(model):
    qp(model)
    with model.solve() as res:
        assert res.getclm() == Claim.GLOBAL
        assert near(res.getbnd(), 0.5)
        assert res.getnnode() == 0


def test_unproved(model):
    x = model.addvar(1, lb=-1.0, ub=1.0)
    model.addobj(-x[0] * x[0])
    with model.solve() as res:
        assert res.getclm() == Claim.LOCAL
        assert res.getbnd() == -math.inf


def test_maximised(model):
    x = model.addvar(1, lb=0.0, ub=1.0)
    model.addobj(x[0], sense=ObjectiveSense.MAXIMIZE)
    with model.solve() as res:
        assert near(res.getobj(), 1.0)
        assert near(res.getbnd(), 1.0)
        assert res.getnnode() == 0


@pytest.mark.parametrize(
    "kind",
    [VariableKind.CONTINUOUS, VariableKind.INTEGER],
)
def test_scaled(env, kind):
    ends = []
    for form in (scaled, grouped):
        with biyos.Model(env) as model:
            x = model.addvar(2, [kind] * 2, lb=[-3.0] * 2, ub=[3.0] * 2)
            model.addobj(form(x[0], x[1]))
            terms = indexed(model.getquadterm())
            assert terms == ([0] * 3, [0, 0, 1], [0, 1, 1], [4.0, 2.0, 1.0])
            assert model.getnexpr() == (1, 1)
            with model.solve() as res:
                claim = res.gettrm(), res.getclm(), res.getfit()
                ends.append((claim, res.getobj(), res.getbnd(), res.getx(x)))
    assert ends[0] == ends[1]


def test_integer(env, model):
    x = knapsack(model)
    nodes, solutions = [], []
    env.addhook(nodes.append, EventKind.NODE, EventLevel.INFO)
    env.addhook(solutions.append, EventKind.SOLUTION, EventLevel.INFO)
    with model.solve() as res:
        assert res.gettrm() == Termination.OPTIMAL
        assert res.getclm() == Claim.GLOBAL
        assert res.getprim() == ResultStatus.FEASIBLE
        assert near(res.getobj(), 16.5)
        assert res.getobj() <= res.getbnd() <= 16.51
        assert res.getx(x[0]) == 3.0
        assert res.getx(x[1]) == 0.0
        assert near(res.getx(x[2]), 1.5)
        assert res.getnnode() == len(nodes) > 1
        names = [res.gettest(idx).name for idx in range(res.getntest())]
    assert solutions
    assert names == ["optgap", "nodes", "deadline"]


def test_integer_infeasible(model):
    x = knapsack(model, lb=20.5)
    model.setvarbnd(x[2], lb=0.0, ub=0.0)
    model.setopt("prop_tighten", False)
    with model.solve() as res:
        assert res.gettrm() == Termination.INFEASIBLE
        assert res.getclm() == Claim.GLOBAL
        assert res.getprim() == ResultStatus.NONE
        assert res.getbnd() == -math.inf
        assert math.isnan(res.getobj())
        assert all(map(math.isnan, res.getx(x)))
        assert res.getfit() == Fit.NONE


@pytest.mark.parametrize(
    "upper, fit",
    [(3e-4 + 5e-7, Fit.EXACT), (3e-4 - 5e-7, Fit.TOLERANCE)],
)
def test_fit(model, upper, fit):
    x = model.addvar(knd=VariableKind.INTEGER, lb=0.0, ub=10.0)
    model.addobj(x, sense=ObjectiveSense.MAXIMIZE)
    model.addcon(1e-4 * x, ub=upper)
    with model.solve() as res:
        assert res.getclm() == Claim.GLOBAL
        assert res.getx(x) == 3.0
        assert res.getfit() == fit


def test_propagated(model):
    x = model.addvar(1, lb=2.0)
    model.addcon(x[0] * x[0], ub=1.0)
    with model.solve() as res:
        assert res.gettrm() == Termination.INFEASIBLE
        assert res.getclm() == Claim.GLOBAL
        assert res.getprim() == ResultStatus.INFEASIBLE
        assert res.getbnd() == math.inf
        assert near(res.getx(x), [2.0])


def test_tests(model):
    qp(model)
    with model.solve() as res:
        tests = [res.gettest(idx) for idx in range(res.getntest())]
    found = {test.name: (test.kind, test.verdict) for test in tests}
    assert found == TESTS
    assert all(isinstance(test, Criterion) for test in tests)
    named = {test.name: test for test in tests}
    feasibility = named["feasibility"]
    assert feasibility.value <= feasibility.threshold
    assert feasibility.absolute > 0.0 and feasibility.relative > 0.0
    iterations = named["iterations"]
    assert 0 < iterations.value < iterations.threshold
    assert math.isnan(iterations.scale)


def test_selections(model):
    x, row = qp(model)
    with model.solve() as res:
        point = res.getx([0, 1])
        assert res.getx(0) == point[0]
        assert res.getx(x[1]) == point[1]
        assert res.getx(range(2)) == point
        assert res.getx([1, 0, 1]) == [point[1], point[0], point[1]]
        assert res.getx([]) == []
        assert res.getconmul(row) == res.getconmul(0)
        assert res.getconmul([0]) == [res.getconmul(row)]
        assert res.getvarmul(range(2)) == res.getvarmul(x)


def test_outside(model):
    qp(model)
    with model.solve() as res:
        assert refusal(res.getx, [2]) == UNKNOWN_VARIABLE
        assert refusal(res.getvarmul, range(1, 3)) == UNKNOWN_VARIABLE
        assert "constraint 1" in refusal(res.getconmul, 1)
        assert "test 9" in refusal(res.gettest, 9)
        assert "test -1" in refusal(res.gettest, -1)


def test_refused(model):
    qp(model)
    model.addvar(1, knd=[VariableKind.SEMICONTINUOUS], ub=[1.0])
    with pytest.raises(biyos.Error) as caught:
        model.solve()
    assert caught.value.code == NOTSUP
    assert caught.value.model is model


def test_callback(model):
    x = model.addvar()
    f = model.addfun()
    model.addobj(f)
    cb = model.addcb([f])
    model.setcbf(cb, raising)
    model.setcbg(cb, [f], [x], raising)
    model.setcbh(cb, [x], [x], raising)
    with pytest.raises(biyos.Error) as caught:
        model.solve()
    assert caught.value.code == CALLBACK
    assert isinstance(caught.value.__cause__, ValueError)


def test_outlives(env):
    model = biyos.Model(env)
    x, row = qp(model)
    res = model.solve()
    model.setvarbnd(0, lb=1.0)
    assert near(res.getx(x), [0.5, 1.5])
    model.close()
    assert near(res.getx(x), [0.5, 1.5])
    del model, x, row
    gc.collect()
    assert near(res.getx([0, 1]), [0.5, 1.5])
    assert near(res.getconmul(0), -1.0)
    res.close()


def test_deleted(model):
    x, _ = qp(model)
    spare = model.addvar(lb=0.0, ub=1.0)
    with model.solve() as res:
        model.delvar(spare)
        with pytest.raises(ValueError, match="predates a deletion"):
            res.getx(x)
        with pytest.raises(ValueError, match="predates a deletion"):
            res.getx(model.addvar())
        assert near(res.getx([0, 1]), [0.5, 1.5])


def test_other(env, model):
    qp(model)
    with biyos.Model(env) as other, model.solve() as res:
        y = other.addvar(2)
        with pytest.raises(ValueError, match="of another model"):
            res.getx(y)


def test_close(model):
    qp(model)
    res = model.solve()
    res.close()
    res.close()
    with pytest.raises(ValueError, match="the result is closed"):
        res.getobj()
    with pytest.raises(ValueError, match="the result is closed"):
        res.gettrm()
    with pytest.raises(ValueError, match="the result is closed"):
        res.getbnd()
    with pytest.raises(ValueError, match="the result is closed"):
        res.getnnode()
    with pytest.raises(ValueError, match="the result is closed"):
        res.getx(0)


def test_env_close(env, model):
    qp(model)
    res = model.solve()
    env.close()
    with pytest.raises(ValueError, match="the result is closed"):
        res.getntest()


def test_collected(env, model, monkeypatch):
    statuses = []
    spy = partial(freed, statuses, lib.BIYOS_freeres)
    monkeypatch.setattr(lib, "BIYOS_freeres", spy)
    qp(model)
    model.solve()
    gc.collect()
    assert env.getopt("seed") == 0
    assert statuses == [OK]


def test_copy(model):
    qp(model)
    with model.solve() as res:
        with pytest.raises(TypeError, match="cannot be copied"):
            copy.copy(res)
        with pytest.raises(TypeError, match="cannot be copied"):
            copy.deepcopy(res)


def test_busy(env, model):
    qp(model)
    seen = []
    hook = partial(read_during, model, seen)
    env.addhook(hook, EventKind.ITERATION, EventLevel.INFO)
    with model.solve():
        pass
    assert seen and all("read-only" in text for text in seen)


def read_during(model, seen, event):
    with pytest.raises(biyos.Error) as caught:
        model.addvar()
    seen.append(str(caught.value))


def test_interrupt(env, model):
    qp(model)
    env.addhook(partial(interrupt, env), EventKind.ITERATION, EventLevel.INFO)
    with model.solve() as res:
        assert res.gettrm() == Termination.STOP
