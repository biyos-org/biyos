"""Solves a linear model with two integer variables by a tree search.

Guide: Integer variables."""

import biyos


def build(model):
    x = model.addvar(2, knd=biyos.VariableKind.INTEGER, lb=0.0, ub=5.0)
    model.addobj(5 * x[0] + 4 * x[1], sense=biyos.ObjectiveSense.MAXIMIZE)
    model.addcon(6 * x[0] + 4 * x[1], ub=24.0)
    model.addcon(x[0] + 2 * x[1], ub=6.0)
    return x


def report(res, x):
    print(f"termination {res.gettrm().name}, claim {res.getclm().name}")
    if res.getprim() != biyos.ResultStatus.NONE:
        x0, x1 = map(int, res.getx(x))
        print(f"objective {res.getobj():.3f} at ({x0}, {x1})")
        print(f"bound {res.getbnd():.3f} after {res.getnnode()} nodes")


with biyos.Env() as env, biyos.Model(env) as model:
    x = build(model)
    with model.solve() as res:
        report(res, x)
        assert res.getclm() == biyos.Claim.GLOBAL
