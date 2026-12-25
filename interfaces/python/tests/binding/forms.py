from typing import TypeAlias

from typing_extensions import assert_type

from biyos import (
    Claim,
    Complement,
    Complements,
    Condition,
    Cone,
    ConeKind,
    Cones,
    Constraint,
    Constraints,
    Criterion,
    Expression,
    Fit,
    Function,
    Functions,
    Indicator,
    Indicators,
    Logical,
    Model,
    Objective,
    Objectives,
    ObjectiveSense,
    PiecewiseLinear,
    PiecewiseLinears,
    Result,
    ResultStatus,
    SpecialOrderedSet,
    SpecialOrderedSetKind,
    SpecialOrderedSets,
    Termination,
    Variable,
    Variables,
    VariableKind,
    ifelse,
)

one = 0
flat = [0, 1]
nested = [[0, 1], [1, 2]]
real = 1.0
reals = [1.0, 2.0]
table = [[1.0, 2.0], [3.0, 4.0]]
name = "a"
names = ["a", "b"]

Pair: TypeAlias = tuple[float, float]
Pairs: TypeAlias = tuple[list[float], list[float]]
Tolerance: TypeAlias = tuple[float | None, float | None]
Tolerances: TypeAlias = tuple[list[float | None], list[float | None]]
Label: TypeAlias = str | None
Labels: TypeAlias = list[str | None]


def linear(mdl: Model) -> None:
    mdl.addlinterm(one, one, real)
    mdl.addlinterm(one, flat, reals)
    mdl.addlinterm(flat, flat, reals)
    mdl.addlinterm(flat, nested, table)
    mdl.addlinterm(one, one, reals)  # type: ignore[call-overload]
    mdl.addlinterm(one, one, table)  # type: ignore[call-overload]
    mdl.addlinterm(one, flat, real)  # type: ignore[call-overload]
    mdl.addlinterm(one, flat, table)  # type: ignore[arg-type]
    mdl.addlinterm(one, nested, real)  # type: ignore[call-overload]
    mdl.addlinterm(one, nested, reals)  # type: ignore[arg-type]
    mdl.addlinterm(one, nested, table)  # type: ignore[arg-type]
    mdl.addlinterm(flat, one, real)  # type: ignore[call-overload]
    mdl.addlinterm(flat, one, reals)  # type: ignore[call-overload]
    mdl.addlinterm(flat, one, table)  # type: ignore[call-overload]
    mdl.addlinterm(flat, flat, real)  # type: ignore[call-overload]
    mdl.addlinterm(flat, flat, table)  # type: ignore[arg-type]
    mdl.addlinterm(flat, nested, real)  # type: ignore[call-overload]
    mdl.addlinterm(flat, nested, reals)  # type: ignore[arg-type]


def columns(mdl: Model) -> None:
    mdl.addclinterm(one, one, real)
    mdl.addclinterm(one, flat, reals)
    mdl.addclinterm(flat, nested, table)
    mdl.addclinterm(one, one, reals)  # type: ignore[call-overload]
    mdl.addclinterm(one, one, table)  # type: ignore[call-overload]
    mdl.addclinterm(one, flat, real)  # type: ignore[call-overload]
    mdl.addclinterm(one, flat, table)  # type: ignore[arg-type]
    mdl.addclinterm(one, nested, real)  # type: ignore[call-overload]
    mdl.addclinterm(one, nested, reals)  # type: ignore[arg-type]
    mdl.addclinterm(one, nested, table)  # type: ignore[arg-type]
    mdl.addclinterm(flat, one, real)  # type: ignore[call-overload]
    mdl.addclinterm(flat, one, reals)  # type: ignore[call-overload]
    mdl.addclinterm(flat, one, table)  # type: ignore[call-overload]
    mdl.addclinterm(flat, flat, real)  # type: ignore[call-overload]
    mdl.addclinterm(flat, flat, reals)  # type: ignore[arg-type]
    mdl.addclinterm(flat, flat, table)  # type: ignore[arg-type]
    mdl.addclinterm(flat, nested, real)  # type: ignore[call-overload]
    mdl.addclinterm(flat, nested, reals)  # type: ignore[arg-type]


def quadratic(mdl: Model) -> None:
    mdl.addquadterm(one, one, one, real)
    mdl.addquadterm(one, flat, flat, reals)
    mdl.addquadterm(flat, flat, flat, reals)
    mdl.addquadterm(flat, nested, nested, table)
    mdl.addquadterm(one, one, one, reals)  # type: ignore[call-overload]
    mdl.addquadterm(one, one, one, table)  # type: ignore[call-overload]
    mdl.addquadterm(one, flat, flat, real)  # type: ignore[call-overload]
    mdl.addquadterm(one, flat, flat, table)  # type: ignore[arg-type]
    mdl.addquadterm(one, nested, nested, real)  # type: ignore[call-overload]
    mdl.addquadterm(one, nested, nested, reals)  # type: ignore[arg-type]
    mdl.addquadterm(one, nested, nested, table)  # type: ignore[arg-type]
    mdl.addquadterm(flat, one, one, real)  # type: ignore[call-overload]
    mdl.addquadterm(flat, one, one, reals)  # type: ignore[call-overload]
    mdl.addquadterm(flat, one, one, table)  # type: ignore[call-overload]
    mdl.addquadterm(flat, flat, flat, real)  # type: ignore[call-overload]
    mdl.addquadterm(flat, flat, flat, table)  # type: ignore[arg-type]
    mdl.addquadterm(flat, nested, nested, real)  # type: ignore[call-overload]
    mdl.addquadterm(flat, nested, nested, reals)  # type: ignore[arg-type]


def pairs(mdl: Model) -> None:
    mdl.addquadterm(one, one, flat, real)  # type: ignore[call-overload]
    mdl.addquadterm(one, one, nested, real)  # type: ignore[call-overload]
    mdl.addquadterm(one, flat, one, reals)  # type: ignore[call-overload]
    mdl.addquadterm(one, flat, nested, reals)  # type: ignore[arg-type]
    mdl.addquadterm(flat, flat, one, reals)  # type: ignore[call-overload]
    mdl.addquadterm(flat, flat, nested, reals)  # type: ignore[arg-type]
    mdl.addquadterm(flat, nested, one, table)  # type: ignore[call-overload]
    mdl.addquadterm(flat, nested, flat, table)  # type: ignore[arg-type]


def views(mdl: Model, f: Functions, x: Variables) -> None:
    mdl.addlinterm(f[0], x[0], real)
    mdl.addlinterm(f[0], x, reals)
    mdl.addlinterm(f, x, reals)
    mdl.addlinterm(f, [x, flat], table)
    mdl.addclinterm(x[0], f, reals)
    mdl.addclinterm(x, [f, flat], table)
    mdl.addquadterm(f, [x, x], [x, flat], table)
    mdl.setvarbnd(x[0], real, real)
    mdl.setvarbnd(x, reals, reals)
    mdl.setindvar(one, x[0], 1)
    mdl.setindvar(flat, x, [1, 0])
    mdl.setcst(f, real)
    mdl.setcst(f[0], [real])  # type: ignore[call-overload]


def variables(mdl: Model) -> None:
    kind = VariableKind.INTEGER
    assert_type(mdl.addvar(), Variable)
    assert_type(mdl.addvar(knd=kind, lb=real, ub=real), Variable)
    assert_type(mdl.addvar(2, [kind, kind], reals, reals), Variables)
    mdl.setvarbnd(one, real, None)
    mdl.setvarbnd(flat, ub=reals)
    mdl.setvarknd(one, kind)
    mdl.setvarknd(flat, [kind, kind])
    mdl.setvartol(one, real, real)
    mdl.setvartol(flat, reals, None)
    mdl.setvarstart(one, real)
    mdl.setvarstart(flat, reals)
    mdl.setvarstart(flat, real)
    mdl.setvarmulstart(one, real)
    mdl.setvarmulstart(flat, reals)
    mdl.setvarname(one, name)
    mdl.setvarname(flat, names)
    mdl.setvarname(flat, name)
    assert_type(mdl.getvarbnd(one), Pair)
    assert_type(mdl.getvarbnd(flat), Pairs)
    assert_type(mdl.getvarknd(one), VariableKind)
    assert_type(mdl.getvarknd(flat), list[VariableKind])
    assert_type(mdl.getvartol(one), Tolerance)
    assert_type(mdl.getvartol(flat), Tolerances)
    assert_type(mdl.getvarstart(one), float | None)
    assert_type(mdl.getvarstart(flat), list[float | None])
    assert_type(mdl.getvarmulstart(one), float | None)
    assert_type(mdl.getvarmulstart(flat), list[float | None])
    assert_type(mdl.getvar(one), tuple[VariableKind, float, float])
    assert_type(
        mdl.getvar(flat), tuple[list[VariableKind], list[float], list[float]]
    )
    assert_type(mdl.getvarname(one), Label)
    assert_type(mdl.getvarname(flat), Labels)
    mdl.setvarbnd(flat, ub=real)
    mdl.setvarknd(flat, kind)
    mdl.setvartol(flat, real)
    assert_type(mdl.addvar(2, kind, real, real), Variables)
    mdl.setvarbnd(one, reals)  # type: ignore[call-overload]
    mdl.setvarknd(one, [kind])  # type: ignore[call-overload]
    mdl.setvartol(one, rtol=reals)  # type: ignore[call-overload]
    mdl.setvarstart(one, reals)  # type: ignore[call-overload]
    mdl.setvarmulstart(one, reals)  # type: ignore[call-overload]
    mdl.setvarname(one, names)  # type: ignore[call-overload]
    mdl.addvar(lb=reals)  # type: ignore[call-overload]


def functions(mdl: Model) -> None:
    assert_type(mdl.addfun(), Function)
    assert_type(mdl.addfun(2), Functions)
    mdl.addcst(one, real)
    mdl.addcst(flat, reals)
    mdl.setcst(one, None)
    mdl.setcst(flat, reals)
    mdl.setfunname(one, name)
    mdl.setfunname(flat, names)
    mdl.attachexpr(one, 0)
    mdl.attachexpr(flat, [0, 1])
    assert_type(mdl.getcst(one), float)
    assert_type(mdl.getcst(flat), list[float])
    assert_type(mdl.getfunname(one), Label)
    assert_type(mdl.getfunname(flat), Labels)
    mdl.addcst(flat, real)
    mdl.setcst(flat, real)
    mdl.attachexpr(flat, 0)
    mdl.addcst(one, reals)  # type: ignore[call-overload]
    mdl.setcst(one, reals)  # type: ignore[call-overload]
    mdl.setfunname(one, names)  # type: ignore[call-overload]
    mdl.attachexpr(one, [0])  # type: ignore[call-overload]


def constraints(mdl: Model) -> None:
    assert_type(mdl.addcon(one, real, real), Constraint)
    assert_type(mdl.addcon(flat, reals, reals), Constraints)
    mdl.setconbnd(one, real, real)
    mdl.setconbnd(flat, reals, reals)
    mdl.setcontol(one, atol=real)
    mdl.setcontol(flat, reals, reals)
    mdl.setconmulstart(one, real)
    mdl.setconmulstart(flat, reals)
    mdl.setconname(one, name)
    mdl.setconname(flat, names)
    assert_type(mdl.getconbnd(one), Pair)
    assert_type(mdl.getconbnd(flat), Pairs)
    assert_type(mdl.getcontol(one), Tolerance)
    assert_type(mdl.getcontol(flat), Tolerances)
    assert_type(mdl.getconmulstart(one), float | None)
    assert_type(mdl.getconmulstart(flat), list[float | None])
    assert_type(mdl.getcon(one), tuple[Function, float, float])
    assert_type(mdl.getcon(flat), tuple[Functions, list[float], list[float]])
    assert_type(mdl.getconname(one), Label)
    assert_type(mdl.getconname(flat), Labels)
    mdl.setconbnd(flat, real)
    mdl.setcontol(flat, None, real)
    mdl.setconbnd(one, real, reals)  # type: ignore[call-overload]
    mdl.setcontol(one, reals)  # type: ignore[call-overload]
    mdl.setconmulstart(one, reals)  # type: ignore[call-overload]
    mdl.setconname(one, names)  # type: ignore[call-overload]


def expressions(mdl: Model, x: Variables) -> None:
    assert_type(mdl.addcon(x[0] * x[1], real, real), Constraint)
    assert_type(mdl.addcon(x[0], ub=real), Constraint)
    assert_type(mdl.addcon([x[0] * x[1], x[1] * x[1]], reals), Constraints)
    assert_type(mdl.addcon([x[0], x[1]], ub=reals), Constraints)
    assert_type(mdl.addcon(x[0] <= real), Constraint)
    assert_type(mdl.addcon([x[0] <= real]), Constraints)
    mdl.addcon([x[0]], real)
    mdl.addcon(x[0] * x[1], reals, reals)  # type: ignore[call-overload]
    assert_type(mdl.addccon(x[0], x[0] * x[1]), Complement)
    assert_type(mdl.addccon(one, x[1] - 1, real, real), Complement)
    assert_type(mdl.addccon(x[0] + 1, one), Complement)
    assert_type(mdl.addccon([x[0]], [x[1] + x[0]]), Complements)
    assert_type(mdl.addccon(flat, [x[0], x[1]], ub=reals), Complements)
    assert_type(mdl.addccon([x[0], x[1]], x[0] * x[1]), Complements)
    mdl.addccon(x[0], [x[1]])  # type: ignore[call-overload]
    mdl.addccon(x[0] <= real, x[1])  # type: ignore[call-overload]


def mixed(mdl: Model, x: Variables) -> None:
    var_first = [x[0], x[1] + 1]
    expr_first = [x[0] * x[1], x[1]]
    assert_type(mdl.addcon([x[0], x[1] + 1], lb=real), Constraints)
    assert_type(mdl.addcon(var_first, reals), Constraints)
    assert_type(mdl.addcon(expr_first, ub=reals), Constraints)
    assert_type(mdl.addobj([x[0] * x[1], x[1]]), Objectives)
    assert_type(mdl.addobj(var_first, coef=reals), Objectives)
    assert_type(mdl.addobj(expr_first), Objectives)
    assert_type(mdl.addccon(var_first, expr_first), Complements)
    assert_type(mdl.addccon(expr_first, var_first, ub=reals), Complements)
    assert_type(mdl.addccon(flat, var_first), Complements)
    assert_type(mdl.addccon(expr_first, x[0] + x[1]), Complements)
    for item in var_first:
        assert_type(mdl.addcon(item, real, real), Constraint)
        assert_type(mdl.addobj(item, coef=real), Objective)
        assert_type(mdl.addccon(item, one), Complement)
        assert_type(mdl.addccon(one, item), Complement)
        assert_type(mdl.addccon(var_first, item), Complements)
        mdl.addcon(item, reals)  # type: ignore[call-overload]
        mdl.addccon(item, var_first)  # type: ignore[call-overload]


def logical(mdl: Model, x: Variables) -> None:
    low = x[0] <= real
    either = low | (x[1] >= real)
    cmp_first = [low, either]
    cond_first = [~low, x[1] >= real]
    assert_type(either.operands, tuple[Logical, ...])
    assert_type(mdl.addcon([x[0] <= real, either]), Constraints)
    assert_type(mdl.addcon([low & (x[1] >= real), low]), Constraints)
    assert_type(mdl.addcon(cmp_first), Constraints)
    assert_type(mdl.addcon(cond_first), Constraints)
    assert_type(mdl.addcon(list(either.operands)), Constraints)
    for item in cmp_first:
        assert_type(mdl.addcon(item), Constraint)
        assert_type(ifelse(item, x[0], real), Expression)
        assert_type(item & low, Condition)
        assert_type(low & item, Condition)
        assert_type(item | either, Condition)
        assert_type(either | item, Condition)
        assert_type(~item, Condition)
        mdl.addcon(item, reals)  # type: ignore[call-overload]


def objectives(mdl: Model, x: Variables) -> None:
    sense = ObjectiveSense.MAXIMIZE
    assert_type(mdl.addobj(one, sense, 2, real), Objective)
    assert_type(mdl.addobj(x[0] * x[1], coef=real), Objective)
    assert_type(mdl.addobj(flat, [sense, sense]), Objectives)
    assert_type(mdl.addobj([x[0], x[1]], coef=reals), Objectives)
    mdl.setobjsense(one, sense)
    mdl.setobjsense(flat, [sense, sense])
    mdl.setobjprio(one, 2)
    mdl.setobjprio(flat, [2, 1])
    mdl.setobjcoef(one, real)
    mdl.setobjcoef(flat, reals)
    mdl.setobjtol(one, real, real)
    mdl.setobjtol(flat, reals, reals)
    mdl.setobjname(one, name)
    mdl.setobjname(flat, names)
    assert_type(mdl.getobjsense(one), ObjectiveSense)
    assert_type(mdl.getobjsense(flat), list[ObjectiveSense])
    assert_type(mdl.getobjprio(one), int)
    assert_type(mdl.getobjprio(flat), list[int])
    assert_type(mdl.getobjcoef(one), float)
    assert_type(mdl.getobjcoef(flat), list[float])
    assert_type(mdl.getobjtol(one), Pair)
    assert_type(mdl.getobjtol(flat), Pairs)
    assert_type(mdl.getobj(one), tuple[Function, ObjectiveSense, int, float])
    assert_type(
        mdl.getobj(flat),
        tuple[Functions, list[ObjectiveSense], list[int], list[float]],
    )
    assert_type(mdl.getobjname(one), Label)
    assert_type(mdl.getobjname(flat), Labels)
    mdl.setobjsense(flat, sense)
    mdl.setobjprio(flat, 2)
    mdl.setobjcoef(flat, real)
    mdl.setobjtol(flat, real)
    mdl.addobj(flat, coef=real)
    mdl.setobjsense(one, [sense])  # type: ignore[call-overload]
    mdl.setobjprio(one, [2])  # type: ignore[call-overload]
    mdl.setobjcoef(one, reals)  # type: ignore[call-overload]
    mdl.setobjtol(one, reals)  # type: ignore[call-overload]
    mdl.setobjname(one, names)  # type: ignore[call-overload]
    mdl.addobj(one, [sense])  # type: ignore[call-overload]


def indicators(mdl: Model) -> None:
    assert_type(mdl.addind(one, 1, one, real, real), Indicator)
    assert_type(mdl.addind(flat, [1, 0], flat, ub=reals), Indicators)
    mdl.setindbnd(one, real, real)
    mdl.setindbnd(flat, reals, reals)
    mdl.setindvar(one, one, 1)
    mdl.setindvar(flat, flat, [1, 0])
    mdl.setindvar(one, val=0)
    mdl.setindname(one, name)
    mdl.setindname(flat, names)
    assert_type(mdl.getindbnd(one), Pair)
    assert_type(mdl.getindbnd(flat), Pairs)
    assert_type(mdl.getindvar(one), tuple[Variable, int])
    assert_type(mdl.getindvar(flat), tuple[Variables, list[int]])
    assert_type(mdl.getind(one), tuple[Variable, int, Function, float, float])
    assert_type(
        mdl.getind(flat),
        tuple[Variables, list[int], Functions, list[float], list[float]],
    )
    assert_type(mdl.getindname(one), Label)
    assert_type(mdl.getindname(flat), Labels)
    mdl.setindbnd(flat, real)
    mdl.setindvar(flat, one)
    mdl.setindvar(flat, val=0)
    mdl.addind(flat, [1, 0], flat, real)
    mdl.setindbnd(one, reals)  # type: ignore[call-overload]
    mdl.setindvar(one, flat)  # type: ignore[call-overload]
    mdl.setindvar(one, val=[0])  # type: ignore[call-overload]
    mdl.setindname(one, names)  # type: ignore[call-overload]
    mdl.addind(one, [1], one)  # type: ignore[call-overload]


def others(mdl: Model) -> None:
    assert_type(mdl.same(mdl), bool)
    sos = SpecialOrderedSetKind.ONE
    assert_type(mdl.addsos(sos, var=flat, coef=reals), SpecialOrderedSet)
    assert_type(mdl.addsos([sos], [2], flat), SpecialOrderedSets)
    assert_type(mdl.addpwl(x=reals, y=reals), PiecewiseLinear)
    assert_type(mdl.addpwl([2], reals, reals), PiecewiseLinears)
    cone = ConeKind.POWER
    assert_type(mdl.addcone(cone, fun=flat, prm=reals), Cone)
    assert_type(mdl.addcone([cone], [2], flat, [2], reals), Cones)
    assert_type(mdl.addccon(one, one, real, real), Complement)
    assert_type(mdl.addccon(flat, flat, ub=reals), Complements)
    mdl.setsosname(one, name)
    mdl.setsosname(flat, names)
    mdl.setconetol(one, real, real)
    mdl.setconetol(flat, reals, reals)
    mdl.setconename(one, name)
    mdl.setconename(flat, names)
    mdl.setcconbnd(one, real, real)
    mdl.setcconbnd(flat, reals, reals)
    mdl.setccontol(one, real, real)
    mdl.setccontol(flat, reals, reals)
    mdl.setcconname(one, name)
    mdl.setcconname(flat, names)
    assert_type(mdl.getsosname(one), Label)
    assert_type(mdl.getsosname(flat), Labels)
    assert_type(mdl.getconetol(one), Tolerance)
    assert_type(mdl.getconetol(flat), Tolerances)
    assert_type(mdl.getconename(one), Label)
    assert_type(mdl.getconename(flat), Labels)
    assert_type(mdl.getcconbnd(one), Pair)
    assert_type(mdl.getcconbnd(flat), Pairs)
    assert_type(mdl.getccontol(one), Tolerance)
    assert_type(mdl.getccontol(flat), Tolerances)
    assert_type(mdl.getccon(one), tuple[Function, Function, float, float])
    assert_type(
        mdl.getccon(flat),
        tuple[Functions, Functions, list[float], list[float]],
    )
    assert_type(mdl.getcconname(one), Label)
    assert_type(mdl.getcconname(flat), Labels)
    mdl.setconetol(flat, real)
    mdl.setcconbnd(flat, real)
    mdl.setccontol(flat, real)
    mdl.addccon(flat, flat, real)
    mdl.addind(flat, 1, one)
    mdl.setsosname(one, names)  # type: ignore[call-overload]
    mdl.addsos(sos, [2], flat)  # type: ignore[call-overload]
    mdl.addsos([sos], var=flat)  # type: ignore[call-overload]
    mdl.addpwl(reals, reals)  # type: ignore[call-overload]
    mdl.addcone(cone, [2], flat)  # type: ignore[call-overload]
    mdl.addcone(cone, fun=flat, prmcnt=[2])  # type: ignore[call-overload]
    mdl.setconetol(one, reals)  # type: ignore[call-overload]
    mdl.setconename(one, names)  # type: ignore[call-overload]
    mdl.setcconbnd(one, reals)  # type: ignore[call-overload]
    mdl.setccontol(one, reals)  # type: ignore[call-overload]
    mdl.setcconname(one, names)  # type: ignore[call-overload]
    mdl.addccon(one, flat)  # type: ignore[call-overload]
    mdl.addpwl([2], real, reals)  # type: ignore[call-overload]


def lookups(mdl: Model) -> None:
    assert_type(mdl.findvar(names), Variables)
    assert_type(mdl.findfun(names), Functions)
    assert_type(mdl.findcon(names), Constraints)
    assert_type(mdl.findobj(names), Objectives)
    assert_type(mdl.findind(names), Indicators)
    assert_type(mdl.findsos(names), SpecialOrderedSets)
    assert_type(mdl.findcone(names), Cones)
    assert_type(mdl.findccon(names), Complements)


def callbacks(mdl: Model) -> None:
    assert_type(mdl.getcbfun(0), Functions)
    assert_type(mdl.getcbvar(0), Variables | None)


def terms(mdl: Model) -> None:
    assert_type(mdl.getrlinterm(), tuple[Functions, Variables, list[float]])
    assert_type(mdl.getclinterm(), tuple[Functions, Variables, list[float]])
    assert_type(
        mdl.getquadterm(), tuple[Functions, Variables, Variables, list[float]]
    )


def members(mdl: Model) -> None:
    assert_type(
        mdl.getsos(),
        tuple[list[SpecialOrderedSetKind], list[int], Variables, list[float]],
    )
    assert_type(mdl.getcone(), tuple[list[ConeKind], list[int], Functions])
    assert_type(mdl.getgpat(), tuple[list[int], Variables])
    assert_type(mdl.gethpat(), tuple[list[int], Variables])


def results(mdl: Model, x: Variable, c: Constraints) -> None:
    res = mdl.solve()
    assert_type(res, Result)
    assert_type(res.gettrm(), Termination)
    assert_type(res.getprim(), ResultStatus)
    assert_type(res.getdual(), ResultStatus)
    assert_type(res.getclm(), Claim)
    assert_type(res.getfit(), Fit)
    assert_type(res.getobj(), float)
    assert_type(res.getbnd(), float)
    assert_type(res.getnnode(), int)
    assert_type(res.getx(one), float)
    assert_type(res.getx(x), float)
    assert_type(res.getx(flat), list[float])
    assert_type(res.getconmul(one), float)
    assert_type(res.getconmul(c), list[float])
    assert_type(res.getvarmul(range(2)), list[float])
    assert_type(res.getntest(), int)
    assert_type(res.gettest(one), Criterion)
