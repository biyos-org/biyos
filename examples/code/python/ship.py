"""Ships goods from two plants to three shops at the lowest cost.

Guide: The Python package."""

import biyos

stock = [30.0, 35.0]
need = [20.0, 25.0, 15.0]
cost = [[4.0, 6.0, 9.0], [5.0, 3.0, 7.0]]


def build(model):
    plants, shops = range(len(stock)), range(len(need))
    ship = [model.addvar(len(need), lb=0) for _ in plants]
    model.addcon([sum(ship[p]) <= stock[p] for p in plants])
    received = [sum(ship[p][s] for p in plants) for s in shops]
    model.addcon([received[s] == need[s] for s in shops])
    bill = [cost[p][s] * ship[p][s] for p in plants for s in shops]
    model.addobj(sum(bill))
    return ship


with biyos.Env() as env, biyos.Model(env) as model:
    ship = build(model)
    with model.solve() as res:
        print(res.gettrm().name, res.getclm().name)
        print(f"cost {res.getobj():.1f}")
        for plant, row in enumerate(ship):
            print(f"plant {plant}:", *(f"{x:.1f}" for x in res.getx(row)))
