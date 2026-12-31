"""Solves a two-variable quadratic program with one linear constraint and
prints the claim, the solution, the multiplier and the result's tests.

Guide: Solving."""

import biyos


def build(model):
    x = model.addvar(2, lb=0.0)
    model.addobj(5 - 2 * x[0] - 4 * x[1] + x[0] * x[0] + x[1] * x[1])
    row = model.addcon(x[0] + x[1], ub=2.0)
    return x, row


def report(res, x, row):
    print(f"termination {res.gettrm().name}, claim {res.getclm().name}")
    if res.getclm() != biyos.Claim.NONE:
        x0, x1 = res.getx(x)
        print(f"objective {res.getobj():.3f} at ({x0:.3f}, {x1:.3f})")
        print(f"row multiplier {res.getconmul(row):.3f}")
    for idx in range(res.getntest()):
        test = res.gettest(idx)
        print(test.name, test.verdict.name)


with biyos.Env() as env, biyos.Model(env) as model:
    x, row = build(model)
    with model.solve() as res:
        report(res, x, row)
        assert res.getclm() == biyos.Claim.GLOBAL
