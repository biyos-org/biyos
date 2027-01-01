import pytest

import biyos
from biyos import FileFormat
from listed import indexed
from samples import CONE_CBF, LP_MPS, LP_NL, STRUCTURE_MPS, written

UNSUPPORTED = -201
FILEIO = -401
BADARG = -100


@pytest.fixture
def env():
    with biyos.Env() as env:
        yield env


def summary(model):
    variables = range(model.getnvar())
    constraints = range(model.getncon())
    objectives = range(model.getnobj())
    return (
        model.getname(),
        model.getvarname(variables),
        model.getvarbnd(variables),
        model.getvarknd(variables),
        model.getconname(constraints),
        model.getconbnd(constraints),
        model.getobjname(objectives),
        model.getobjsense(objectives),
        model.getcst(range(model.getnfun())),
        indexed(model.getrlinterm()),
    )


def test_round_trip(env, tmp_path):
    source = written(tmp_path / "source.mps", LP_MPS)
    path = tmp_path / "lp.mps"
    with biyos.Model.read(env, source, FileFormat.MPS) as model:
        model.write(path, FileFormat.MPS)
        with biyos.Model.read(env, path, FileFormat.MPS) as back:
            assert summary(back) == summary(model)


def test_native(env, tmp_path):
    source = written(tmp_path / "source.mps", STRUCTURE_MPS)
    path = tmp_path / "structure.bys"
    with biyos.Model.read(env, source, FileFormat.MPS) as model:
        model.write(path, FileFormat.BYS)
        with biyos.Model.read(env, path, FileFormat.BYS) as back:
            assert model.same(back)


def structure(model):
    sets = range(model.getnsos())
    names = model.getsosname(sets)
    indicators = indexed(model.getind())
    return summary(model), indicators, indexed(model.getsos()), names


def test_structure(env, tmp_path):
    source = written(tmp_path / "source.mps", STRUCTURE_MPS)
    path = tmp_path / "structure.mps"
    with biyos.Model.read(env, source, FileFormat.MPS) as model:
        assert model.getnind() == 2
        assert model.getsosname(range(2)) == ["pick", None]
        model.write(path, FileFormat.MPS)
        with biyos.Model.read(env, path, FileFormat.MPS) as back:
            assert structure(back) == structure(model)


def test_unwritable(env, tmp_path):
    path = str(tmp_path / "absent" / "lp.mps")
    with biyos.Model(env) as model, pytest.raises(biyos.Error) as caught:
        model.write(path, FileFormat.MPS)
    assert caught.value.code == FILEIO
    assert str(caught.value) == f"file access: file '{path}': cannot be opened"


def test_fixed_read_only(env, tmp_path):
    path = str(tmp_path / "lp.mps")
    with biyos.Model(env) as model, pytest.raises(biyos.Error) as caught:
        model.write(path, FileFormat.FIXED_MPS)
    assert caught.value.code == UNSUPPORTED
    reason = "fixed MPS files are read, never written"
    assert str(caught.value) == f"unsupported: file '{path}': {reason}"


def test_nl(env, tmp_path):
    source = written(tmp_path / "source.nl", LP_NL)
    path = tmp_path / "lp.nl"
    with biyos.Model.read(env, source, FileFormat.NL) as model:
        model.write(path, FileFormat.NL)
        with biyos.Model.read(env, path, FileFormat.NL) as back:
            assert model.same(back)


def test_cbf(env, tmp_path):
    source = written(tmp_path / "source.cbf", CONE_CBF)
    path = tmp_path / "cone.cbf"
    with biyos.Model.read(env, source, FileFormat.CBF) as model:
        assert model.getncone() == 1
        model.write(path, FileFormat.CBF)
        with biyos.Model.read(env, path, FileFormat.CBF) as back:
            assert model.same(back)


@pytest.mark.parametrize(
    "kind",
    [FileFormat.MPS, FileFormat.NL, FileFormat.BYS],
)
def test_scaled(env, tmp_path, kind):
    path = tmp_path / "scaled"
    with biyos.Model(env) as model:
        x = model.addvar(2)
        model.addobj(0.1 * x[0] * (0.3 * x[0]) + (2 * x[1]) ** 2)
        model.write(path, kind)
        with biyos.Model.read(env, path, kind) as back:
            terms = indexed(back.getquadterm())
            assert terms == ([0, 0], [0, 1], [0, 1], [0.1 * 0.3, 4.0])
            assert back.getnexpr() == (1, 1)


def test_refused(env, tmp_path):
    with biyos.Model(env) as model:
        with pytest.raises(biyos.Error) as caught:
            model.write(tmp_path / "lp.mps", 7)
        assert caught.value.code == BADARG
        with pytest.raises(TypeError):
            model.write(b"lp.mps", FileFormat.MPS)
        with pytest.raises(TypeError):
            model.write(tmp_path / "lp.mps", "MPS")
        with pytest.raises(ValueError):
            model.write("lp\0.mps", FileFormat.MPS)
