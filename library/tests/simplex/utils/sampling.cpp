#include "sampling.hpp"

#include "core/numeric/zero.hpp"

#include <vector>

namespace biyos::test
{

namespace
{

using Range = Program::Range;

struct Plan
{
    std::vector<Real> x;
    std::vector<Real> y;
    bool feasible;
    bool priced;
};

bool chance(Engine &engine, std::size_t percent)
{
    return pick(engine, 100) < percent;
}

Real integer(Engine &engine, std::size_t reach)
{
    return static_cast<Real>(pick(engine, 2 * reach + 1)) - static_cast<Real>(reach);
}

std::vector<Real> integers(Engine &engine, std::size_t size, std::size_t reach)
{
    std::vector<Real> values(size);
    for (Real &value : values)
    {
        value = integer(engine, reach);
    }
    return values;
}

Range range_around(Engine &engine, Real value)
{
    const Real below = value - static_cast<Real>(pick(engine, 4));
    const Real above = value + static_cast<Real>(pick(engine, 4));
    switch (pick(engine, 5))
    {
    case 0:
        return at_least(below);
    case 1:
        return at_most(above);
    case 2:
        return {.lower = below, .upper = above + 1.0};
    case 3:
        return exactly(value);
    default:
        return kUnbounded;
    }
}

Column random_column(Engine &engine, std::size_t rows, std::size_t density)
{
    Column column;
    for (std::size_t i = 0; i < rows; ++i)
    {
        const Real value = integer(engine, 3);
        if (chance(engine, density) && !is_zero(value))
        {
            column.push_back({.row = to_index(i), .value = value});
        }
    }
    return column;
}

Real signed_well(Engine &engine, const Range &range, Real d)
{
    const bool lower = range.lower > -kInfinity;
    const bool upper = range.upper < kInfinity;
    const Real push = static_cast<Real>(pick(engine, 3));
    if (lower && upper)
    {
        return d;
    }
    return lower ? push : (upper ? -push : 0.0);
}

Real cost_of(Engine &engine, const Program::Variable &variable, const Plan &plan)
{
    const Real drawn = integer(engine, 4);
    if (!plan.priced)
    {
        return drawn;
    }
    Real cost = signed_well(engine, variable.range, drawn);
    for (const Term &term : variable.column)
    {
        cost += term.value * plan.y[to_size(term.row)];
    }
    return cost;
}

Program::Row row_of(Engine &engine, const Plan &plan, Real activity, Real price)
{
    const Real constant = chance(engine, 20) ? integer(engine, 4) : 0.0;
    const Real value = activity + constant + (plan.feasible ? 0.0 : integer(engine, 3));
    const Range range = range_around(engine, value);
    const bool free = price > 0.0 ? range.lower == -kInfinity : range.upper == kInfinity;
    return {.range = plan.priced && !is_zero(price) && free ? exactly(value) : range,
            .constant = constant};
}

}

Program random_program(Engine &engine, std::size_t size)
{
    const std::size_t rows = pick(engine, size + 1);
    const std::size_t columns = pick(engine, size + 2);
    const std::size_t density = 20 + pick(engine, 80);
    const Plan plan{.x = integers(engine, columns, 3),
                    .y = integers(engine, rows, 2),
                    .feasible = chance(engine, 70),
                    .priced = chance(engine, 60)};
    Program program;
    std::vector<Real> activity(rows, 0.0);
    for (std::size_t j = 0; j < columns; ++j)
    {
        const bool repeated = j > 0 && chance(engine, 10);
        Program::Variable variable{.cost = 0.0,
                                   .range = range_around(engine, plan.x[j]),
                                   .column = repeated ? program.variables.back().column
                                                      : random_column(engine, rows, density)};
        variable.cost = cost_of(engine, variable, plan);
        for (const Term &term : variable.column)
        {
            activity[to_size(term.row)] += term.value * plan.x[j];
        }
        program.variables.push_back(variable);
    }
    for (std::size_t i = 0; i < rows; ++i)
    {
        program.rows.push_back(row_of(engine, plan, activity[i], plan.y[i]));
    }
    program.constant = integer(engine, 2);
    return program;
}

}
