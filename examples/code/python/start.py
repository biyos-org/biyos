"""Solves a linear problem in two variables and prints its solution.

Guide: Getting started."""

import biyos

with biyos.Env() as env, biyos.Model(env) as model:
    x = model.addvar(lb=0, ub=3)
    y = model.addvar(lb=0)
    model.addcon(x + y <= 4)
    model.addcon(x + 3 * y <= 6)
    model.addobj(3 * x + 2 * y, biyos.ObjectiveSense.MAXIMIZE)
    with model.solve() as res:
        print(res.gettrm().name, res.getclm().name)
        print(f"objective {res.getobj():.3f}")
        print(f"x = {res.getx(x):.3f}, y = {res.getx(y):.3f}")
