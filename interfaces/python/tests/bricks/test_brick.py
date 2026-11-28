from ctypes import (
    CFUNCTYPE,
    POINTER,
    Structure,
    byref,
    c_int,
    c_size_t,
    c_void_p,
    sizeof,
)

import pytest

from biyos import Error
from biyos._brick import Brick
from biyos._capi import ERR_BRICK

COUNT = CFUNCTYPE(
    c_int, c_void_p, POINTER(c_int), c_size_t, POINTER(c_size_t)
)
PREPARE = CFUNCTYPE(c_int, c_void_p, c_size_t)


class TallyTable(Structure):
    _fields_ = (("size", c_size_t), ("count", COUNT), ("prepare", PREPARE))


class Tally(Brick):
    _table = TallyTable

    def _count(self, data, values, n, found):
        found[0] = self.count(values[:n])

    def _prepare(self, data, most):
        self.prepare(most)


class Positive(Tally):
    def count(self, values):
        return sum(1 for value in values if value > 0)


class Prepared(Positive):
    def __init__(self):
        super().__init__()
        self.most = 0

    def prepare(self, most):
        self.most = most


class Broken(Tally):
    def __init__(self, error):
        super().__init__()
        self.error = error

    def count(self, values):
        raise self.error


def counted(brick, *values):
    found = c_size_t()
    array = (c_int * len(values))(*values)
    status = brick._filled().count(None, array, len(values), byref(found))
    return status, found.value


def failed(brick):
    counted(brick, 1)
    return Error("brick: tally brick 'user': count returned -1", ERR_BRICK)


def test_size():
    assert Positive()._filled().size == sizeof(TallyTable)


def test_count():
    assert counted(Positive(), 1, -2, 3) == (0, 2)


def test_missing():
    assert not Positive()._filled().prepare


def test_prepare():
    brick = Prepared()
    assert brick._filled().prepare(None, 5) == 0
    assert brick.most == 5


def test_kept():
    brick = Positive()
    assert brick._filled() is brick._filled()


def test_raised():
    brick = Broken(ValueError("bad"))
    assert counted(brick, 1) == (-1, 0)


def test_cause():
    brick = Broken(ValueError("bad"))
    error = failed(brick)
    with pytest.raises(Error) as caught:
        brick._raise(error)
    assert caught.value is error
    assert caught.value.code == ERR_BRICK
    assert isinstance(caught.value.__cause__, ValueError)


def test_interrupt():
    brick = Broken(KeyboardInterrupt())
    error = failed(brick)
    with pytest.raises(KeyboardInterrupt):
        brick._raise(error)


def test_other():
    brick = Broken(ValueError("bad"))
    counted(brick, 1)
    error = Error("invalid argument: x", -100)
    with pytest.raises(Error) as caught:
        brick._raise(error)
    assert caught.value.__cause__ is None


def test_uncaused():
    brick = Positive()
    error = failed(brick)
    with pytest.raises(Error) as caught:
        brick._raise(error)
    assert caught.value.__cause__ is None
