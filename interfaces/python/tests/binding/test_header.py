from ctypes import POINTER, c_uint64, sizeof

import biyos
from biyos import _capi, _header
from biyos._capi import lib
from biyos._convert import numbers
from header import group

VARIABLES = {
    "BIYOS_VARKND_CONT": biyos.VariableKind.CONTINUOUS,
    "BIYOS_VARKND_BIN": biyos.VariableKind.BINARY,
    "BIYOS_VARKND_INT": biyos.VariableKind.INTEGER,
    "BIYOS_VARKND_SEMICONT": biyos.VariableKind.SEMICONTINUOUS,
    "BIYOS_VARKND_SEMIINT": biyos.VariableKind.SEMIINTEGER,
}

SOURCES = {
    "BIYOS_OPTSRC_MDL": biyos.OptionSource.MODEL,
    "BIYOS_OPTSRC_ENV": biyos.OptionSource.ENV,
    "BIYOS_OPTSRC_DFLT": biyos.OptionSource.DEFAULT,
}

SCOPES = {
    "BIYOS_OPTSCOPE_MDL": biyos.OptionScope.MODEL,
    "BIYOS_OPTSCOPE_ENV": biyos.OptionScope.ENV,
}

FLAGS = {
    "BIYOS_LDLFLG_INRT": biyos.FactorFlag.INERTIA,
    "BIYOS_LDLFLG_REENT": biyos.FactorFlag.REENTRANT,
    "BIYOS_LDLFLG_DET": biyos.FactorFlag.REPEATABLE,
    "BIYOS_LDLFLG_INVAR": biyos.FactorFlag.INVARIANT,
    "BIYOS_LDLFLG_QDEF": biyos.FactorFlag.QUASIDEFINITE,
}

CLAIMS = {
    "BIYOS_LDLCLM_NONE": biyos.FactorClaim.NONE,
    "BIYOS_LDLCLM_EXACT": biyos.FactorClaim.EXACT,
    "BIYOS_LDLCLM_NEAR": biyos.FactorClaim.PERTURBED,
}

TERMINATIONS = {
    "BIYOS_TRM_NONE": biyos.Termination.NONE,
    "BIYOS_TRM_OPTIMAL": biyos.Termination.OPTIMAL,
    "BIYOS_TRM_LOCAL": biyos.Termination.LOCAL,
    "BIYOS_TRM_NEARLOCAL": biyos.Termination.NEAR_LOCAL,
    "BIYOS_TRM_ITERLIM": biyos.Termination.ITERATION_LIMIT,
    "BIYOS_TRM_TIMELIM": biyos.Termination.TIME_LIMIT,
    "BIYOS_TRM_CPULIM": biyos.Termination.CPU_LIMIT,
    "BIYOS_TRM_EVALLIM": biyos.Termination.EVALUATION_LIMIT,
    "BIYOS_TRM_STOP": biyos.Termination.STOP,
    "BIYOS_TRM_NODELIM": biyos.Termination.NODE_LIMIT,
    "BIYOS_TRM_INFEAS": biyos.Termination.INFEASIBLE,
    "BIYOS_TRM_LOCINFEAS": biyos.Termination.LOCALLY_INFEASIBLE,
    "BIYOS_TRM_UNBND": biyos.Termination.UNBOUNDED,
    "BIYOS_TRM_SLOW": biyos.Termination.SLOW,
    "BIYOS_TRM_NUMERIC": biyos.Termination.NUMERIC,
}

STATUSES = {
    "BIYOS_RES_NONE": biyos.ResultStatus.NONE,
    "BIYOS_RES_FEAS": biyos.ResultStatus.FEASIBLE,
    "BIYOS_RES_NEARFEAS": biyos.ResultStatus.NEAR_FEASIBLE,
    "BIYOS_RES_INFEAS": biyos.ResultStatus.INFEASIBLE,
    "BIYOS_RES_CER": biyos.ResultStatus.CERTIFICATE,
    "BIYOS_RES_NEARCER": biyos.ResultStatus.NEAR_CERTIFICATE,
    "BIYOS_RES_UNKNOWN": biyos.ResultStatus.UNKNOWN,
}

FITS = {
    "BIYOS_FIT_NONE": biyos.Fit.NONE,
    "BIYOS_FIT_EXACT": biyos.Fit.EXACT,
    "BIYOS_FIT_TOL": biyos.Fit.TOLERANCE,
}

CRITERIA = {
    "BIYOS_TESTKND_CONV": biyos.CriterionKind.CONVERGENCE,
    "BIYOS_TESTKND_LIM": biyos.CriterionKind.LIMIT,
    "BIYOS_TESTKND_DET": biyos.CriterionKind.DETECTION,
}

VERDICTS = {
    "BIYOS_VRD_PASS": biyos.Verdict.PASSED,
    "BIYOS_VRD_FAIL": biyos.Verdict.FAILED,
    "BIYOS_VRD_SKIP": biyos.Verdict.SKIPPED,
}

OPERATORS = {
    "BIYOS_OP_CONST": biyos.Operator.CONSTANT,
    "BIYOS_OP_VAR": biyos.Operator.VARIABLE,
    "BIYOS_OP_SUM": biyos.Operator.SUM,
    "BIYOS_OP_PROD": biyos.Operator.PRODUCT,
    "BIYOS_OP_NEG": biyos.Operator.NEGATION,
    "BIYOS_OP_DIV": biyos.Operator.DIVISION,
    "BIYOS_OP_CPOW": biyos.Operator.CONSTANT_POWER,
    "BIYOS_OP_POW": biyos.Operator.POWER,
    "BIYOS_OP_EXP": biyos.Operator.EXP,
    "BIYOS_OP_LOG": biyos.Operator.LOG,
    "BIYOS_OP_SQRT": biyos.Operator.SQRT,
    "BIYOS_OP_SIN": biyos.Operator.SIN,
    "BIYOS_OP_COS": biyos.Operator.COS,
    "BIYOS_OP_TAN": biyos.Operator.TAN,
    "BIYOS_OP_ABS": biyos.Operator.ABS,
    "BIYOS_OP_MAX": biyos.Operator.MAX,
    "BIYOS_OP_MIN": biyos.Operator.MIN,
    "BIYOS_OP_ASIN": biyos.Operator.ASIN,
    "BIYOS_OP_ACOS": biyos.Operator.ACOS,
    "BIYOS_OP_ATAN": biyos.Operator.ATAN,
    "BIYOS_OP_SINH": biyos.Operator.SINH,
    "BIYOS_OP_COSH": biyos.Operator.COSH,
    "BIYOS_OP_TANH": biyos.Operator.TANH,
    "BIYOS_OP_ASINH": biyos.Operator.ASINH,
    "BIYOS_OP_ACOSH": biyos.Operator.ACOSH,
    "BIYOS_OP_ATANH": biyos.Operator.ATANH,
    "BIYOS_OP_ENT": biyos.Operator.ENTROPY,
    "BIYOS_OP_SPOW": biyos.Operator.SIGN_POWER,
    "BIYOS_OP_ERF": biyos.Operator.ERF,
    "BIYOS_OP_NODE": biyos.Operator.NODE,
    "BIYOS_OP_PWL": biyos.Operator.PIECEWISE_LINEAR,
    "BIYOS_OP_KEEP": biyos.Operator.KEEP,
    "BIYOS_OP_REF": biyos.Operator.REFERENCE,
    "BIYOS_OP_ATAN2": biyos.Operator.ATAN2,
    "BIYOS_OP_LE": biyos.Operator.LESS_EQUAL,
    "BIYOS_OP_GE": biyos.Operator.GREATER_EQUAL,
    "BIYOS_OP_EQ": biyos.Operator.EQUAL,
    "BIYOS_OP_LT": biyos.Operator.LESS,
    "BIYOS_OP_GT": biyos.Operator.GREATER,
    "BIYOS_OP_NE": biyos.Operator.NOT_EQUAL,
    "BIYOS_OP_AND": biyos.Operator.AND,
    "BIYOS_OP_OR": biyos.Operator.OR,
    "BIYOS_OP_NOT": biyos.Operator.NOT,
    "BIYOS_OP_IF": biyos.Operator.IF,
}

FORMATS = {
    "BIYOS_FILEFMT_MPS": biyos.FileFormat.MPS,
    "BIYOS_FILEFMT_FIXMPS": biyos.FileFormat.FIXED_MPS,
    "BIYOS_FILEFMT_NL": biyos.FileFormat.NL,
    "BIYOS_FILEFMT_BYS": biyos.FileFormat.BYS,
    "BIYOS_FILEFMT_CBF": biyos.FileFormat.CBF,
}

SENSES = {
    "BIYOS_OBJSENSE_MIN": biyos.ObjectiveSense.MINIMIZE,
    "BIYOS_OBJSENSE_MAX": biyos.ObjectiveSense.MAXIMIZE,
}

CONES = {
    "BIYOS_CONEKND_NONNEG": biyos.ConeKind.NONNEGATIVE,
    "BIYOS_CONEKND_SOC": biyos.ConeKind.SECOND_ORDER,
    "BIYOS_CONEKND_RSOC": biyos.ConeKind.ROTATED,
    "BIYOS_CONEKND_EXP": biyos.ConeKind.EXPONENTIAL,
    "BIYOS_CONEKND_DEXP": biyos.ConeKind.DUAL_EXPONENTIAL,
    "BIYOS_CONEKND_POW": biyos.ConeKind.POWER,
    "BIYOS_CONEKND_DPOW": biyos.ConeKind.DUAL_POWER,
    "BIYOS_CONEKND_PSD": biyos.ConeKind.SEMIDEFINITE,
}

SIZES = {
    "c_real": 8,
    "c_index": 4,
    "c_integer": 4,
    "c_offset": 8,
    "c_mask": 8,
}

ALIASES = {"Real": "c_real", "Index": "c_index", "Offset": "c_offset"}


def declared(name):
    return getattr(lib, name).argtypes is not None


def test_functions():
    assert [name for name in _header.FUNCTIONS if not declared(name)] == []


def test_kinds():
    names = [name for name in dir(_capi) if name.startswith("OPTKND_")]
    paired = {f"BIYOS_{name}": getattr(_capi, name) for name in names}
    assert group("BIYOS_OPTKND_") == paired


def test_variable_kinds():
    assert set(VARIABLES.values()) == set(biyos.VariableKind)
    assert group("BIYOS_VARKND_") == VARIABLES


def test_operators():
    assert set(OPERATORS.values()) == set(biyos.Operator)
    assert group("BIYOS_OP_") == OPERATORS


def test_cone_kinds():
    assert set(CONES.values()) == set(biyos.ConeKind)
    assert group("BIYOS_CONEKND_") == CONES


def test_senses():
    assert set(SENSES.values()) == set(biyos.ObjectiveSense)
    assert group("BIYOS_OBJSENSE_") == SENSES


def test_formats():
    assert set(FORMATS.values()) == set(biyos.FileFormat)
    assert group("BIYOS_FILEFMT_") == FORMATS


def test_sos_kinds():
    kinds = biyos.SpecialOrderedSetKind
    names = {f"BIYOS_SOSKND_{kind.name}": kind for kind in kinds}
    assert group("BIYOS_SOSKND_") == names


def test_checking():
    names = {f"BIYOS_CHK_{value.name}": value for value in biyos.Checking}
    assert group("BIYOS_CHK_") == names


def test_differences():
    names = {f"BIYOS_FD_{value.name}": value for value in biyos.Differences}
    assert group("BIYOS_FD_") == names


def test_stopping():
    names = {f"BIYOS_STOP_{value.name}": value for value in biyos.Stopping}
    assert group("BIYOS_STOP_") == names


def test_barrier_mode():
    names = {
        f"BIYOS_BARMODE_{value.name}": value for value in biyos.BarrierMode
    }
    assert group("BIYOS_BARMODE_") == names


def test_factor_flags():
    assert set(FLAGS.values()) == set(biyos.FactorFlag)
    assert group("BIYOS_LDLFLG_") == FLAGS


def test_factor_claims():
    assert set(CLAIMS.values()) == set(biyos.FactorClaim)
    assert group("BIYOS_LDLCLM_") == CLAIMS


def test_terminations():
    assert set(TERMINATIONS.values()) == set(biyos.Termination)
    assert group("BIYOS_TRM_") == TERMINATIONS


def test_statuses():
    assert set(STATUSES.values()) == set(biyos.ResultStatus)
    assert group("BIYOS_RES_") == STATUSES


def test_criteria():
    assert set(CRITERIA.values()) == set(biyos.CriterionKind)
    assert group("BIYOS_TESTKND_") == CRITERIA


def test_verdicts():
    assert set(VERDICTS.values()) == set(biyos.Verdict)
    assert group("BIYOS_VRD_") == VERDICTS


def test_claims():
    names = {f"BIYOS_CLM_{value.name}": value for value in biyos.Claim}
    assert group("BIYOS_CLM_") == names


def test_fits():
    assert set(FITS.values()) == set(biyos.Fit)
    assert group("BIYOS_FIT_") == FITS


def test_sources():
    assert set(SOURCES.values()) == set(biyos.OptionSource)
    assert group("BIYOS_OPTSRC_") == SOURCES


def test_scopes():
    assert set(SCOPES.values()) == set(biyos.OptionScope)
    assert group("BIYOS_OPTSCOPE_") == SCOPES


def test_ok():
    assert _header.BIYOS_OK == _capi.OK


def test_brick():
    assert _header.BIYOS_ERR_BRICK == _capi.ERR_BRICK


def test_infinity():
    assert _header.BIYOS_INF == biyos.inf


def test_masks():
    masks = [c_uint64, c_uint64]
    assert list(lib.BIYOS_setenvflgopt.argtypes[2:]) == masks
    assert list(lib.BIYOS_setmdlflgopt.argtypes[2:]) == masks
    pointers = [POINTER(c_uint64), POINTER(c_uint64)]
    assert list(lib.BIYOS_getenvflgopt.argtypes[2:]) == pointers
    assert list(lib.BIYOS_getmdlflgopt.argtypes[2:]) == pointers
    assert list(lib.BIYOS_getoptflgdflt.argtypes[2:]) == pointers
    assert lib.BIYOS_getoptflg.argtypes[3] == POINTER(c_uint64)


def test_sizes():
    found = {name: sizeof(getattr(numbers, name)) for name in SIZES}
    assert found == SIZES


def test_signs():
    assert numbers.c_index(-1).value == -1
    assert numbers.c_integer(-1).value == -1
    assert numbers.c_offset(-1).value == -1
    assert numbers.c_mask(-1).value == 2**64 - 1


def held(name):
    return type(getattr(numbers, name)(0).value)


def test_aliases():
    for alias, name in ALIASES.items():
        assert getattr(numbers, alias) is held(name)
