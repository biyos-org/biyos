from ctypes import byref, sizeof

import pytest

import biyos
from biyos import FactorClaim, FactorFlag, FactorReport, LinearSolver
from biyos._capi import FactorRecord, FactorTable
from biyos._convert.numbers import (
    c_index,
    c_integer,
    c_mask,
    c_offset,
    c_real,
)


class Diagonal(LinearSolver):
    flags = FactorFlag.INERTIA | FactorFlag.REPEATABLE

    def __init__(self):
        super().__init__()
        self.hints = None
        self.pivots = []

    def analyse(self, n, cnt, row, sign, pair, order, scale):
        self.hints = (cnt, row, sign, pair, order, scale)

    def factor(self, val):
        self.pivots = val
        zeros = [k for k, pivot in enumerate(val) if pivot == 0]
        positive = sum(1 for pivot in val if pivot > 0)
        negative = len(val) - positive - len(zeros)
        found = (positive, negative, zeros, len(val) - len(zeros))
        return FactorReport(FactorClaim.EXACT, *found)

    def solve(self, rhs):
        return [[b / p for b, p in zip(x, self.pivots)] for x in rhs]


class Improving(Diagonal):
    def __init__(self):
        super().__init__()
        self.raised = 0

    def improve(self):
        self.raised += 1
        return self.raised < 2


class Short(Diagonal):
    def solve(self, rhs):
        return [x[:-1] for x in rhs]


class Missing(Diagonal):
    def solve(self, rhs):
        return rhs[:-1]


class Crowded(Diagonal):
    def factor(self, val):
        return FactorReport(FactorClaim.EXACT, zeros=[0] * (len(val) + 1))


def analysed(solver, signs=None):
    table = solver._filled()
    cnt = (c_offset * 3)(1, 1, 1)
    row = (c_index * 3)(0, 1, 2)
    sign = None if signs is None else (c_integer * 3)(*signs)
    status = table.analyse(3, cnt, row, sign, None, None, None, None)
    return table, status


def factored(solver, *values):
    table, _ = analysed(solver)
    zeroidx = (c_index * 3)()
    record = FactorRecord(size=sizeof(FactorRecord), zeroidx=zeroidx)
    status = table.factor((c_real * 3)(*values), byref(record), None)
    return status, record, list(zeroidx)


def solved(solver, *rhs):
    factored(solver, 2.0, -4.0, 1.0)
    values = (c_real * len(rhs))(*rhs)
    status = solver._filled().solve(len(rhs) // 3, values, None)
    return status, list(values)


def test_size():
    assert Diagonal()._filled().size == sizeof(FactorTable)


def test_optional():
    table = Diagonal()._filled()
    assert not table.newinst
    assert not table.freeinst
    assert not table.improve


def test_flags():
    flg = c_mask()
    assert Diagonal()._filled().getflg(byref(flg), None) == 0
    assert flg.value == FactorFlag.INERTIA | FactorFlag.REPEATABLE


def test_none():
    class Plain(Diagonal):
        flags = FactorFlag(0)

    flg = c_mask(7)
    Plain()._filled().getflg(byref(flg), None)
    assert flg.value == 0


def test_hints():
    solver = Diagonal()
    assert analysed(solver, (1, -1, 1))[1] == 0
    assert solver.hints == ([1, 1, 1], [0, 1, 2], [1, -1, 1], None, None, None)


def test_report():
    status, record, zeroidx = factored(Diagonal(), 2.0, -4.0, 0.0)
    assert status == 0
    assert record.clm == FactorClaim.EXACT
    counts = (record.npos, record.nneg, record.nzero, record.rank)
    assert counts == (1, 1, 1, 2)
    assert zeroidx[0] == 2


def test_crowded():
    status, record, _ = factored(Crowded(), 1.0, 1.0, 1.0)
    assert status == -1
    assert record.nzero == 0


def test_solve():
    status, values = solved(Diagonal(), 2.0, 4.0, 3.0, 4.0, -8.0, 1.0)
    assert status == 0
    assert values == [1.0, -1.0, 3.0, 2.0, 2.0, 1.0]


@pytest.mark.parametrize("solver", [Short, Missing])
def test_mismatch(solver):
    assert solved(solver(), 2.0, 4.0, 3.0, 4.0, -8.0, 1.0)[0] == -1


def test_improve():
    solver = Improving()
    table = solver._filled()
    done = c_integer(-1)
    assert table.improve(byref(done), None) == 0
    assert done.value == 1
    table.improve(byref(done), None)
    assert done.value == 0


def test_abstract():
    table = LinearSolver()._filled()
    cnt = (c_offset * 1)(1)
    row = (c_index * 1)(0)
    assert table.analyse(1, cnt, row, None, None, None, None, None) == -1


def test_register():
    with biyos.Env() as env:
        env.addfactor("diagonal", Diagonal())
        with pytest.raises(biyos.Error) as caught:
            env.addfactor("diagonal", Diagonal())
        env.delfactor("diagonal")
        env.addfactor("diagonal", Diagonal())
    assert caught.value.code == -100


def test_unknown():
    with biyos.Env() as env, pytest.raises(biyos.Error) as caught:
        env.delfactor("diagonal")
    assert caught.value.code == -100


def test_refused():
    with biyos.Env() as env:
        with pytest.raises(biyos.Error) as empty:
            env.addfactor("", Diagonal())
        with pytest.raises(biyos.Error) as native:
            env.delfactor("lapack")
        assert "" not in env._factors
    assert empty.value.code == -100
    assert native.value.code == -100


@pytest.mark.parametrize("arguments", [(1, Diagonal()), ("x", print)])
def test_wrong(arguments):
    with biyos.Env() as env, pytest.raises(TypeError):
        env.addfactor(*arguments)


def test_kept():
    with biyos.Env() as env:
        solver = Diagonal()
        env.addfactor("diagonal", solver)
        assert env._factors["diagonal"] is solver
        env.delfactor("diagonal")
        assert "diagonal" not in env._factors
