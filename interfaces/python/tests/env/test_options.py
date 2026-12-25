from fractions import Fraction
from functools import partial

import pytest

import biyos
from biyos import EventKind, EventLevel, OptionScope, OptionSource
from biyos._capi import OK, OPTKND_FLG, lib
from biyos._versions import version_text
from number import Number
from refusal import LOCKED

INVALID_ARGUMENT = -100

PARTS = [(1, "dual"), (2, "probe"), (1 << 63, "scale")]

DEFAULTS = {
    "seed": 0,
    "maxtime": biyos.inf,
    "checking": biyos.Checking.CHEAP,
    "presolve": True,
    "repro": "",
    "feastol_abs": 1e-6,
    "feastol_rel": 1e-6,
    "inttol": 1e-5,
    "zerotol": 1e-9,
    "maxcputime": biyos.inf,
    "threads": 1,
    "cmptol_abs": 1e-6,
    "cmptol_rel": 1e-6,
    "la_order": "amd",
    "la_scale": "ruiz",
    "la_ruizsweeps": 20,
    "la_ruiztol": 1e-2,
    "la_ldl": "multifrontal",
    "la_pivtol": 1e-2,
    "la_pivzero": 2.220446049250313e-14,
    "la_qddelta": 1e-8,
    "la_kernel": "native",
    "la_refine": "classic",
    "la_refinetol": 2.220446049250313e-16,
    "la_refineratio": 0.5,
    "la_refinecap": 10,
    "fd": biyos.Differences.FORWARD,
    "fd_noise": 2.220446049250313e-16,
    "stopping": biyos.Stopping.AUTO,
    "stattol_abs": 1e-3,
    "stattol_rel": 1e-6,
    "compltol_abs": 1e-3,
    "compltol_rel": 1e-6,
    "maxiter": 3000,
    "ipm_kkt": "augmented",
    "ipm_correct": "inertia",
    "ipm_barrier": "monotone",
    "ipm_step": "boundary",
    "ipm_globalize": "filter",
    "ipm_start": "push",
    "ipm_hessian": "exact",
    "gaptol_abs": biyos.inf,
    "gaptol_rel": 1e-8,
    "ipm_bar_power": 3.0,
    "ipm_bar_low": 1e-6,
    "ipm_bar_high": 1000.0,
    "ipm_bar_mode": biyos.BarrierMode.ADAPTIVE,
    "ipm_bar_ratio": 0.9999,
    "ipm_bar_win": 5,
    "ipm_bar_fall": 0.8,
    "ipm_bar_guard": False,
    "ipm_restore": "feasibility",
    "ipm_kkt_dense": -1,
    "pre_fixed": True,
    "pre_empty": True,
    "pre_single": True,
    "nodesel": "best",
    "optgap_abs": 1e-6,
    "optgap_rel": 1e-4,
    "maxnodes": 2147483647,
    "branchrule": "fractional",
    "ipm_pairs": "penalty",
    "pre_dup": True,
    "prop_passes": 8,
    "prop_tighten": True,
    "pre_free": True,
}

VALUES = {
    "seed": 42,
    "maxtime": 3.5,
    "checking": biyos.Checking.FULL,
    "presolve": False,
    "repro": "replay.txt",
    "feastol_abs": 1e-7,
    "feastol_rel": 1e-8,
    "inttol": 1e-4,
    "zerotol": 1e-12,
    "maxcputime": 60.0,
    "threads": 4,
    "cmptol_abs": 1e-7,
    "cmptol_rel": 1e-8,
    "la_order": "natural",
    "la_scale": "none",
    "la_ruizsweeps": 5,
    "la_ruiztol": 1e-3,
    "la_ldl": "lapack",
    "la_pivtol": 0.1,
    "la_pivzero": 1e-12,
    "la_qddelta": 1e-6,
    "la_kernel": "native",
    "la_refine": "none",
    "la_refinetol": 1e-12,
    "la_refineratio": 0.25,
    "la_refinecap": 3,
    "fd": biyos.Differences.CENTRAL,
    "fd_noise": 1e-10,
    "stopping": biyos.Stopping.KKT,
    "stattol_abs": 1e-5,
    "stattol_rel": 1e-8,
    "compltol_abs": 1e-4,
    "compltol_rel": 1e-7,
    "maxiter": 50,
    "ipm_kkt": "augmented",
    "ipm_correct": "fixed",
    "ipm_barrier": "monotone",
    "ipm_step": "boundary",
    "ipm_globalize": "none",
    "ipm_start": "push",
    "ipm_hessian": "exact",
    "gaptol_abs": 1e-6,
    "gaptol_rel": 1e-9,
    "ipm_bar_power": 2.0,
    "ipm_bar_low": 1e-4,
    "ipm_bar_high": 100.0,
    "ipm_bar_mode": biyos.BarrierMode.FREE,
    "ipm_bar_ratio": 0.99,
    "ipm_bar_win": 3,
    "ipm_bar_fall": 0.5,
    "ipm_bar_guard": True,
    "ipm_restore": "none",
    "ipm_kkt_dense": 50,
    "pre_fixed": False,
    "pre_empty": False,
    "pre_single": False,
    "nodesel": "best",
    "optgap_abs": 1e-3,
    "optgap_rel": 1e-2,
    "maxnodes": 100,
    "branchrule": "fractional",
    "ipm_pairs": "penalty",
    "pre_dup": False,
    "prop_passes": 3,
    "prop_tighten": False,
    "pre_free": False,
}

ENVIRONMENT = {"threads"}

MODEL_DEFAULTS = {
    name: value for name, value in DEFAULTS.items() if name not in ENVIRONMENT
}

MODEL_VALUES = {
    name: value for name, value in VALUES.items() if name not in ENVIRONMENT
}

WRONG = [
    ("seed", 1.5),
    ("seed", True),
    ("seed", "3"),
    ("maxtime", True),
    ("maxtime", "10"),
    ("checking", "full"),
    ("checking", 2.0),
    ("presolve", 1),
    ("repro", b"replay.txt"),
]

NUMBERS = [(0, None), (100, "0.1.0"), (10203, "1.2.3"), (990099, "99.0.99")]

HELD = {
    "seed": "an int",
    "maxtime": "a double",
    "checking": "an enum",
    "presolve": "a bool",
    "repro": "a string",
}

NOT_PAIRS = [3, (1,), (1, 2, 3), [1, 2], "on"]

NOT_MASKS = [("1", 0), (True, 0), (0, 1.0), (0, None)]

WIDE = [(-1, 0), (0, -1), (2**64, 0), (0, 2**64 + 1)]

ENUM_VALUES = {
    "checking": [
        (biyos.Checking.NONE, "none"),
        (biyos.Checking.CHEAP, "cheap"),
        (biyos.Checking.FULL, "full"),
    ],
    "fd": [
        (biyos.Differences.FORWARD, "forward"),
        (biyos.Differences.CENTRAL, "central"),
    ],
    "stopping": [
        (biyos.Stopping.AUTO, "auto"),
        (biyos.Stopping.KKT, "kkt"),
        (biyos.Stopping.GAP, "gap"),
    ],
}


@pytest.fixture
def env():
    with biyos.Env() as env:
        yield env


@pytest.fixture
def model(env):
    with biyos.Model(env) as model:
        yield model


def as_flags(env, monkeypatch, name):
    option = env._option(name)
    monkeypatch.setattr(env, "_lookup", lambda _: (option, OPTKND_FLG))


def shortened(function, handle, opt, cap, *arrays):
    return function(handle, opt, cap - 1, *arrays)


def test_complete(env):
    assert env.getnopt() == len(DEFAULTS)


def test_catalog(env):
    ids = range(1, env.getnopt() + 1)
    names = [env.getoptname(opt) for opt in ids]
    assert set(names) == set(DEFAULTS)
    assert [env._option(name) for name in names] == list(ids)


def test_doc(env):
    assert env.getoptdoc("seed") == "Seed of every random choice."
    assert all(env.getoptdoc(name) for name in DEFAULTS)


def test_scope(env):
    assert env.getoptscope("seed") is OptionScope.MODEL
    assert env.getoptscope("threads") is OptionScope.ENV


@pytest.mark.parametrize("opt", [0, len(DEFAULTS) + 1])
def test_unknown_id(env, opt):
    with pytest.raises(biyos.Error) as caught:
        env.getoptname(opt)
    assert str(caught.value) == f"invalid argument: option {opt}: unknown"
    assert caught.value.code == INVALID_ARGUMENT


@pytest.mark.parametrize("opt", ["seed", True, 1.0])
def test_id_type(env, opt):
    with pytest.raises(TypeError):
        env.getoptname(opt)


def test_id_overflow(env):
    with pytest.raises(OverflowError):
        env.getoptname(2**31)


@pytest.mark.parametrize(
    "read",
    ["getoptdoc", "getoptscope", "getoptflg", "getoptflgdflt", "getoptrepl"],
)
def test_unknown_catalog(env, read):
    with pytest.raises(biyos.Error) as caught:
        getattr(env, read)("seeds")
    assert caught.value.code == INVALID_ARGUMENT


@pytest.mark.parametrize(
    "read",
    ["getoptdoc", "getoptscope", "getoptflg", "getoptflgdflt", "getoptrepl"],
)
def test_catalog_type(env, read):
    with pytest.raises(TypeError):
        getattr(env, read)(1)


@pytest.mark.parametrize("name, default", DEFAULTS.items())
def test_option_default(env, name, default):
    found = env.getoptdflt(name)
    assert type(found) is type(default)
    assert found == default


def test_default_kept(env):
    env.setopt("seed", 42)
    env.setopt("checking", biyos.Checking.FULL)
    assert env.getoptdflt("seed") == 0
    assert env.getoptdflt("checking") is biyos.Checking.CHEAP


def test_flags_default(env, monkeypatch):
    as_flags(env, monkeypatch, "seed")
    message = "option 'seed' is flags, whose default parts getoptflgdflt gives"
    with pytest.raises(TypeError, match=message):
        env.getoptdflt("seed")


def default_parts(handle, opt, on, off):
    on._obj.value = 1
    off._obj.value = 2
    return OK


def test_part_defaults(env, monkeypatch):
    as_flags(env, monkeypatch, "seed")
    monkeypatch.setattr(lib, "BIYOS_getoptflgdflt", default_parts)
    found = env.getoptflgdflt("seed")
    assert found == biyos.Masks(1, 2)
    assert type(found) is biyos.Masks


def test_part_defaults_refused(env, monkeypatch):
    as_flags(env, monkeypatch, "seed")
    with pytest.raises(biyos.Error) as caught:
        env.getoptflgdflt("seed")
    message = "invalid argument: option 'seed': is an int, not flags"
    assert str(caught.value) == message


@pytest.mark.parametrize("name", HELD)
def test_part_defaults_kind(env, name):
    message = f"option '{name}' is {HELD[name]}, which has no parts"
    with pytest.raises(TypeError, match=message):
        env.getoptflgdflt(name)


def test_replacements(env):
    for name in DEFAULTS:
        deprecated = env.getoptver(name).deprecated
        assert (env.getoptrepl(name) is None) == (deprecated is None)


def replaced_by(option, handle, opt, repl):
    repl._obj.value = option
    return OK


def test_replacement(env, monkeypatch):
    replaced = partial(replaced_by, env._option("seed"))
    monkeypatch.setattr(lib, "BIYOS_getoptrepl", replaced)
    assert env.getoptrepl("maxtime") == "seed"


def test_ranges(env):
    assert env.getoptbnd("maxtime") == (0.0, biyos.inf)
    assert env.getoptbnd("seed") == (0, 2**31 - 1)
    assert all(type(bound) is float for bound in env.getoptbnd("maxtime"))
    assert all(type(bound) is int for bound in env.getoptbnd("seed"))


@pytest.mark.parametrize("name", ["checking", "presolve", "repro"])
def test_range_kind(env, name):
    message = f"option '{name}' is {HELD[name]}, which has no range"
    with pytest.raises(TypeError, match=message):
        env.getoptbnd(name)


def test_flags_range(env, monkeypatch):
    as_flags(env, monkeypatch, "seed")
    message = "option 'seed' is flags, which has no range"
    with pytest.raises(TypeError, match=message):
        env.getoptbnd("seed")


@pytest.mark.parametrize("name, listed", ENUM_VALUES.items())
def test_option_values(env, name, listed):
    found = env.getoptval(name)
    assert found == listed
    assert [type(number) for number, _ in found] == [
        type(number) for number, _ in listed
    ]


@pytest.mark.parametrize("name", ["seed", "maxtime", "presolve", "repro"])
def test_value_kind(env, name):
    message = f"option '{name}' is {HELD[name]}, which has no values"
    with pytest.raises(TypeError, match=message):
        env.getoptval(name)


def count_parts(handle, opt, n):
    n._obj.value = len(PARTS)
    return OK


def list_parts(handle, opt, cap, bits, names):
    for k, (bit, name) in enumerate(PARTS):
        bits[k] = bit
        names[k] = name.encode()
    return OK


def test_flags_values(env, monkeypatch):
    as_flags(env, monkeypatch, "seed")
    message = "option 'seed' is flags, whose parts getoptflg lists"
    with pytest.raises(TypeError, match=message):
        env.getoptval("seed")


def test_flag_parts(env, monkeypatch):
    as_flags(env, monkeypatch, "seed")
    monkeypatch.setattr(lib, "BIYOS_getnoptval", count_parts)
    monkeypatch.setattr(lib, "BIYOS_getoptflg", list_parts)
    found = env.getoptflg("seed")
    assert found == PARTS
    assert all(type(bit) is int for bit, _ in found)


@pytest.mark.parametrize("name", ["seed", "maxtime", "checking", "presolve"])
def test_parts_kind(env, name):
    message = f"option '{name}' is {HELD[name]}, which has no parts"
    with pytest.raises(TypeError, match=message):
        env.getoptflg(name)


def test_unknown_values(env):
    with pytest.raises(biyos.Error) as caught:
        env.getoptval("seeds")
    assert caught.value.code == INVALID_ARGUMENT


def test_short_values(env, monkeypatch):
    short = partial(shortened, lib.BIYOS_getoptval)
    monkeypatch.setattr(lib, "BIYOS_getoptval", short)
    with pytest.raises(biyos.Error) as caught:
        env.getoptval("checking")
    message = "invalid argument: argument 'cap': holds 2 of the 3 values"
    assert str(caught.value) == message


@pytest.mark.parametrize("name, default", DEFAULTS.items())
def test_default(env, name, default):
    value = env.getopt(name)
    assert type(value) is type(default)
    assert value == default


@pytest.mark.parametrize("read", ["getopt", "getoptdflt", "getoptbnd"])
def test_unknown_name(env, read):
    with pytest.raises(biyos.Error) as caught:
        getattr(env, read)("seeds")
    assert str(caught.value) == "invalid argument: option 'seeds': unknown"
    assert caught.value.code == INVALID_ARGUMENT


def test_name_kind(env):
    with pytest.raises(TypeError, match="option name must be a str, not int"):
        env.getopt(1)


def test_null_name(env):
    with pytest.raises(ValueError, match="embedded null character"):
        env.getopt("seed\0")


@pytest.mark.parametrize("name, value", VALUES.items())
def test_round_trip(env, name, value):
    env.setopt(name, value)
    found = env.getopt(name)
    assert type(found) is type(value)
    assert found == value


def test_int_double(env):
    env.setopt("maxtime", 10)
    value = env.getopt("maxtime")
    assert type(value) is float
    assert value == 10.0


@pytest.mark.parametrize("name, value", WRONG)
def test_wrong_kind(env, name, value):
    with pytest.raises(TypeError):
        env.setopt(name, value)
    assert env.getopt(name) == DEFAULTS[name]


def test_kind_message(env):
    message = "option 'seed' takes an int, not bool"
    with pytest.raises(TypeError, match=message):
        env.setopt("seed", True)
    message = "option 'seed' takes an int, not str"
    with pytest.raises(TypeError, match=message):
        env.setopt("seed", "3")


def test_index(env):
    env.setopt("seed", Number(5))
    assert env.getopt("seed") == 5


def test_real(env):
    env.setopt("maxtime", Fraction(7, 2))
    assert env.getopt("maxtime") == 3.5


def test_bad_value(env):
    message = "invalid argument: option 'seed': -1 is outside [0, 2147483647]"
    with pytest.raises(biyos.Error) as caught:
        env.setopt("seed", -1)
    assert str(caught.value) == message
    assert caught.value.code == INVALID_ARGUMENT


@pytest.mark.parametrize("checking", list(biyos.Checking))
def test_enum(env, checking):
    env.setopt("checking", int(checking))
    assert env.getopt("checking") is checking


@pytest.mark.parametrize("scheme", list(biyos.Differences))
def test_differences(model, scheme):
    model.setopt("fd", int(scheme))
    assert model.getopt("fd") is scheme


@pytest.mark.parametrize("preset", list(biyos.Stopping))
def test_stopping(model, preset):
    model.setopt("stopping", int(preset))
    assert model.getopt("stopping") is preset


@pytest.mark.parametrize("mode", list(biyos.BarrierMode))
def test_barrier_mode(model, mode):
    model.setopt("ipm_bar_mode", int(mode))
    assert model.getopt("ipm_bar_mode") is mode


@pytest.mark.parametrize(
    "name",
    [
        "stattol_abs",
        "stattol_rel",
        "compltol_abs",
        "compltol_rel",
        "gaptol_abs",
        "gaptol_rel",
        "optgap_abs",
        "optgap_rel",
    ],
)
def test_bad_tolerance(model, name):
    with pytest.raises(biyos.Error) as caught:
        model.setopt(name, -1e-3)
    assert caught.value.code == INVALID_ARGUMENT
    assert model.getopt(name) == DEFAULTS[name]


def test_bad_maxiter(model):
    with pytest.raises(biyos.Error) as caught:
        model.setopt("maxiter", -1)
    assert caught.value.code == INVALID_ARGUMENT
    assert model.getopt("maxiter") == DEFAULTS["maxiter"]


def test_bad_maxnodes(model):
    with pytest.raises(biyos.Error) as caught:
        model.setopt("maxnodes", -1)
    assert caught.value.code == INVALID_ARGUMENT
    assert model.getopt("maxnodes") == DEFAULTS["maxnodes"]


@pytest.mark.parametrize("limit", [0, 2147483647])
def test_maxnodes(model, limit):
    model.setopt("maxnodes", limit)
    assert model.getopt("maxnodes") == limit


@pytest.mark.parametrize("noise", [1.0, 1e-16])
def test_bad_noise(model, noise):
    with pytest.raises(biyos.Error) as caught:
        model.setopt("fd_noise", noise)
    assert caught.value.code == INVALID_ARGUMENT
    assert model.getopt("fd_noise") == DEFAULTS["fd_noise"]


@pytest.mark.parametrize("number", [4, 0, -1])
def test_bad_enum(env, number):
    env.setopt("checking", biyos.Checking.FULL)
    message = (
        f"invalid argument: option 'checking': {number} "
        "is not one of 1 (none), 2 (cheap), 3 (full)"
    )
    with pytest.raises(biyos.Error) as caught:
        env.setopt("checking", number)
    assert str(caught.value) == message
    assert caught.value.code == INVALID_ARGUMENT
    assert env.getopt("checking") is biyos.Checking.FULL


def test_enum_message(env):
    message = "option 'checking' takes an int, not str"
    with pytest.raises(TypeError, match=message):
        env.setopt("checking", "full")


@pytest.mark.parametrize("value", [2**31, 2**32 + 5])
def test_overflow(env, value):
    with pytest.raises(OverflowError):
        env.setopt("seed", value)
    assert env.getopt("seed") == 0


def test_null_value(env):
    with pytest.raises(ValueError, match="embedded null character"):
        env.setopt("repro", "replay\0.txt")
    assert env.getopt("repro") == ""


def test_unicode(env):
    env.setopt("repro", "réplique.txt")
    assert env.getopt("repro") == "réplique.txt"


@pytest.mark.parametrize("name", DEFAULTS)
def test_versions(env, name):
    versions = env.getoptver(name)
    assert versions == biyos.Versions("0.1.0", None, None)
    assert versions.since == "0.1.0"


@pytest.mark.parametrize("number, text", NUMBERS)
def test_version_text(number, text):
    assert version_text(number) == text


def test_unknown_versions(env):
    with pytest.raises(biyos.Error) as caught:
        env.getoptver("seeds")
    assert caught.value.code == INVALID_ARGUMENT


def test_name_versions(env):
    with pytest.raises(TypeError):
        env.getoptver(1)


def test_masks():
    masks = biyos.Masks(on=5, off=2)
    assert masks == (5, 2)
    assert (masks.on, masks.off) == (5, 2)
    assert biyos.Masks._fields == ("on", "off")


@pytest.mark.parametrize("name, held", HELD.items())
def test_flags_kind(env, monkeypatch, name, held):
    message = f"invalid argument: option '{name}': is {held}, not flags"
    as_flags(env, monkeypatch, name)
    with pytest.raises(biyos.Error) as caught:
        env.setopt(name, biyos.Masks(1, 2))
    assert str(caught.value) == message
    assert caught.value.code == INVALID_ARGUMENT
    with pytest.raises(biyos.Error) as caught:
        env.getopt(name)
    assert str(caught.value) == message
    assert caught.value.code == INVALID_ARGUMENT


def test_full_masks(env, monkeypatch):
    as_flags(env, monkeypatch, "seed")
    with pytest.raises(biyos.Error, match="is an int, not flags"):
        env.setopt("seed", (2**64 - 1, 0))


@pytest.mark.parametrize("value", NOT_PAIRS)
def test_not_pair(env, monkeypatch, value):
    as_flags(env, monkeypatch, "seed")
    found = type(value).__name__
    message = rf"option 'seed' takes a pair \(on, off\), not {found}"
    with pytest.raises(TypeError, match=message):
        env.setopt("seed", value)
    monkeypatch.undo()
    assert env.getopt("seed") == 0


@pytest.mark.parametrize("value", NOT_MASKS)
def test_not_mask(env, monkeypatch, value):
    as_flags(env, monkeypatch, "seed")
    message = "option 'seed' o(n|ff) must be an int"
    with pytest.raises(TypeError, match=message):
        env.setopt("seed", value)
    monkeypatch.undo()
    assert env.getopt("seed") == 0


@pytest.mark.parametrize("value", WIDE)
def test_wide_mask(env, monkeypatch, value):
    as_flags(env, monkeypatch, "seed")
    with pytest.raises(OverflowError, match="does not fit in a BIYOS_mask"):
        env.setopt("seed", value)
    monkeypatch.undo()
    assert env.getopt("seed") == 0


@pytest.mark.parametrize("name, default", MODEL_DEFAULTS.items())
def test_model_default(model, name, default):
    value = model.getopt(name)
    assert type(value) is type(default)
    assert value == default
    assert model.getoptsrc(name) is OptionSource.DEFAULT


@pytest.mark.parametrize("name, value", MODEL_VALUES.items())
def test_model_value(env, model, name, value):
    model.setopt(name, value)
    found = model.getopt(name)
    assert type(found) is type(value)
    assert found == value
    assert model.getoptsrc(name) is OptionSource.MODEL
    assert env.getopt(name) == DEFAULTS[name]


@pytest.mark.parametrize("name, value", WRONG)
def test_model_kind(model, name, value):
    with pytest.raises(TypeError):
        model.setopt(name, value)
    assert model.getoptsrc(name) is OptionSource.DEFAULT


def test_model_flags(env, model, monkeypatch):
    as_flags(env, monkeypatch, "seed")
    with pytest.raises(biyos.Error, match="is an int, not flags"):
        model.setopt("seed", biyos.Masks(1, 2))
    with pytest.raises(biyos.Error, match="is an int, not flags"):
        model.getopt("seed")
    with pytest.raises(TypeError, match="takes a pair"):
        model.setopt("seed", 3)
    monkeypatch.undo()
    assert model.getoptsrc("seed") is OptionSource.DEFAULT


@pytest.mark.parametrize("name", sorted(ENVIRONMENT))
def test_model_scope(model, name):
    message = f"invalid argument: option '{name}': has environment scope"
    with pytest.raises(biyos.Error) as caught:
        model.getopt(name)
    assert str(caught.value) == message
    with pytest.raises(biyos.Error, match="has environment scope"):
        model.setopt(name, VALUES[name])


def test_threads_minimum(env):
    message = "invalid argument: option 'threads': 0 is outside [1, 2147483647]"
    with pytest.raises(biyos.Error) as caught:
        env.setopt("threads", 0)
    assert str(caught.value) == message
    assert env.getopt("threads") == 1


def test_model_name(model):
    with pytest.raises(biyos.Error) as caught:
        model.getopt("seeds")
    assert str(caught.value) == "invalid argument: option 'seeds': unknown"
    assert caught.value.code == INVALID_ARGUMENT
    assert caught.value.model is model
    with pytest.raises(biyos.Error) as caught:
        model.setopt("nope", 1)
    assert caught.value.model is model
    with pytest.raises(TypeError, match="option name must be a str, not int"):
        model.delopt(1)


def test_sources(env, model):
    assert model.getoptsrc("maxtime") is OptionSource.DEFAULT
    env.setopt("maxtime", 10.0)
    assert model.getoptsrc("maxtime") is OptionSource.ENV
    model.setopt("maxtime", 5.0)
    assert model.getoptsrc("maxtime") is OptionSource.MODEL
    model.delopt("maxtime")
    assert model.getoptsrc("maxtime") is OptionSource.ENV
    env.setopt("seed", 0)
    assert model.getoptsrc("seed") is OptionSource.ENV


def test_deleted(env, model):
    env.setopt("presolve", False)
    model.setopt("presolve", True)
    model.delopt("presolve")
    assert model.getopt("presolve") is False
    model.delopt("presolve")
    assert model.getopt("presolve") is False
    model.delopt("seed")
    assert model.getoptsrc("seed") is OptionSource.DEFAULT


def test_env_deleted(env, model):
    env.setopt("seed", 3)
    with biyos.Model(env) as own:
        own.setopt("seed", 7)
        env.delopt("seed")
        assert own.getopt("seed") == 7
        assert own.getoptsrc("seed") is OptionSource.MODEL
    assert env.getopt("seed") == 0
    assert model.getoptsrc("seed") is OptionSource.DEFAULT
    env.delopt("seed")
    env.delopt("maxtime")
    assert model.getoptsrc("maxtime") is OptionSource.DEFAULT
    with pytest.raises(biyos.Error, match="option 'nope': unknown"):
        env.delopt("nope")


def test_env_delete_closed():
    env = biyos.Env()
    env.close()
    with pytest.raises(ValueError, match="the environment is closed"):
        env.delopt("seed")


def test_shared(env, model):
    env.setopt("checking", biyos.Checking.FULL)
    assert model.getopt("checking") is biyos.Checking.FULL
    model.setopt("checking", biyos.Checking.NONE)
    env.setopt("checking", biyos.Checking.CHEAP)
    assert model.getopt("checking") is biyos.Checking.NONE
    with biyos.Model(env) as other:
        assert other.getopt("checking") is biyos.Checking.CHEAP


def test_model_refused(env, model):
    message = "invalid argument: option 'seed': -1 is outside [0, 2147483647]"
    env.setopt("seed", 7)
    model.setopt("seed", 3)
    with pytest.raises(biyos.Error) as caught:
        model.setopt("seed", -1)
    assert str(caught.value) == message
    assert caught.value.model is model
    assert model.getopt("seed") == 3
    model.delopt("seed")
    with pytest.raises(biyos.Error):
        model.setopt("seed", -1)
    assert model.getoptsrc("seed") is OptionSource.ENV
    assert model.getopt("seed") == 7


def test_copied(env, model):
    model.setopt("maxtime", 5.0)
    model.setopt("repro", "replay.txt")
    env.setopt("seed", 9)
    with model.copy() as copy:
        model.setopt("maxtime", 6.0)
        assert copy.getopt("maxtime") == 5.0
        assert copy.getopt("repro") == "replay.txt"
        assert copy.getoptsrc("repro") is OptionSource.MODEL
        assert copy.getopt("seed") == 9
        assert copy.getoptsrc("seed") is OptionSource.ENV


def test_moved(env, model):
    model.setopt("maxtime", 5.0)
    env.setopt("seed", 9)
    with biyos.Env() as other:
        other.setopt("seed", 4)
        with model.copy(other) as moved:
            assert moved.getopt("maxtime") == 5.0
            assert moved.getopt("seed") == 4
            assert moved.getoptsrc("seed") is OptionSource.ENV
            assert moved.getoptsrc("presolve") is OptionSource.DEFAULT


def test_model_strings(env, model):
    env.setopt("repro", "a.txt")
    assert model.getopt("repro") == "a.txt"
    model.setopt("repro", "b.txt")
    env.setopt("repro", "c.txt")
    assert model.getopt("repro") == "b.txt"
    assert env.getopt("repro") == "c.txt"
    model.setopt("repro", "réplique.txt")
    assert model.getopt("repro") == "réplique.txt"
    with pytest.raises(ValueError, match="embedded null character"):
        model.setopt("repro", "replay\0.txt")
    assert model.getopt("repro") == "réplique.txt"


def test_model_locked(env, model):
    seen = []

    def change(event):
        changes = [partial(model.setopt, "seed", 3)]
        changes.append(partial(model.delopt, "seed"))
        for action in changes:
            try:
                action()
            except biyos.Error as error:
                seen.append(str(error))
        seen.append(model.getopt("seed"))
        seen.append(model.getoptsrc("seed"))

    model.setopt("seed", 5)
    env.addhook(change, EventKind.MESSAGE, EventLevel.ERROR)
    with pytest.raises(biyos.Error):
        env.setopt("seed", -1)
    assert seen == [LOCKED, LOCKED, 5, OptionSource.MODEL]


@pytest.mark.parametrize("closing", ["model", "env"])
def test_model_closed(closing):
    env = biyos.Env()
    model = biyos.Model(env)
    {"model": model, "env": env}[closing].close()
    actions = [partial(model.setopt, "seed", 1), partial(model.getopt, "seed")]
    actions.append(partial(model.delopt, "seed"))
    actions.append(partial(model.getoptsrc, "seed"))
    for action in actions:
        with pytest.raises(ValueError, match="the model is closed"):
            action()
    env.close()
