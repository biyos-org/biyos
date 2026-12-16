import gc

import pytest

import biyos
from biyos import ObjectiveSense

TOLERANCE = 1e-5
DUAL = 11
PRIMALS = slice(12, 14)


@pytest.fixture
def env():
    with biyos.Env() as env:
        yield env


@pytest.fixture
def model(env):
    with biyos.Model(env) as model:
        yield model


def qp(model, sense):
    x = model.addvar(2, lb=[0.0, 0.0])
    f = 5 - 2 * x[0] - 4 * x[1] + x[0] * x[0] + x[1] * x[1]
    if sense == ObjectiveSense.MAXIMIZE:
        f = -f
    model.addobj(f, sense)
    model.addcon(x[0] + x[1], ub=2.0)


def written(model, path):
    with model.solve() as res:
        res.writesol(path)
    return path.read_text().splitlines()


@pytest.mark.parametrize(
    "sense, dual",
    [(ObjectiveSense.MINIMIZE, -1.0), (ObjectiveSense.MAXIMIZE, 1.0)],
)
def test_dual(model, tmp_path, sense, dual):
    qp(model, sense)
    lines = written(model, tmp_path / "qp.sol")
    assert lines[1:7] == ["", "Options", "3", "1", "1", "0"]
    assert lines[7:11] == ["1", "1", "2", "2"]
    assert float(lines[DUAL]) == pytest.approx(dual, abs=TOLERANCE)
    primals = [float(line) for line in lines[PRIMALS]]
    assert primals == pytest.approx([0.5, 1.5], abs=TOLERANCE)
    assert lines[-1] == "objno 0 1"


def test_path(model, tmp_path):
    qp(model, ObjectiveSense.MINIMIZE)
    with model.solve() as res:
        with pytest.raises(TypeError):
            res.writesol(3)
        with pytest.raises(biyos.Error):
            res.writesol(tmp_path)


def test_changed(model, tmp_path):
    qp(model, ObjectiveSense.MINIMIZE)
    with model.solve() as res:
        model.addvar()
        with pytest.raises(biyos.Error, match="does not fit the model"):
            res.writesol(tmp_path / "qp.sol")


def test_bound(model, tmp_path):
    qp(model, ObjectiveSense.MINIMIZE)
    with model.solve() as res:
        model.setvarbnd(0, lb=0.5)
        with pytest.raises(biyos.Error, match="predates a change"):
            res.writesol(tmp_path / "qp.sol")


def test_name(model, tmp_path):
    qp(model, ObjectiveSense.MINIMIZE)
    with model.solve() as res:
        model.setname("qp")
        with pytest.raises(biyos.Error, match="predates a change"):
            res.writesol(tmp_path / "qp.sol")


def test_deleted(model, tmp_path):
    qp(model, ObjectiveSense.MINIMIZE)
    spare = model.addvar(lb=0.0, ub=1.0)
    with model.solve() as res:
        model.delvar(spare)
        with pytest.raises(ValueError, match="predates a deletion"):
            res.writesol(tmp_path / "qp.sol")


def test_closed(env, tmp_path):
    model = biyos.Model(env)
    qp(model, ObjectiveSense.MINIMIZE)
    with model.solve() as res:
        model.close()
        with pytest.raises(ValueError, match="the model is closed"):
            res.writesol(tmp_path / "qp.sol")
        del model
        gc.collect()
        with pytest.raises(ValueError, match="the model is closed"):
            res.writesol(tmp_path / "qp.sol")
