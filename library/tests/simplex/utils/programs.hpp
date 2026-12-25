#pragma once

#include "basis.hpp"
#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "simplex/form/form.hpp"
#include "simplex/outcome.hpp"

#include <span>
#include <vector>

namespace biyos::test
{

inline constexpr Real kAllowance = 1e-6;

struct Program
{
    struct Range
    {
        Real lower;
        Real upper;
    };

    struct Variable
    {
        Real cost;
        Range range;
        Column column;
    };

    struct Row
    {
        Range range;
        Real constant = 0.0;
    };

    std::vector<Variable> variables;
    std::vector<Row> rows;
    Real constant = 0.0;
    Real allowance = kAllowance;
};

struct Residual
{
    Real objective = 0.0;
    Real primal = 0.0;
    Real dual = 0.0;
    Real gap = 0.0;
    Real values = 0.0;
};

inline constexpr Program::Range kUnbounded{.lower = -kInfinity, .upper = kInfinity};
inline constexpr Program::Range kPositive{.lower = 0.0, .upper = kInfinity};

constexpr Program::Range at_least(Real bound)
{
    return {.lower = bound, .upper = kInfinity};
}

constexpr Program::Range at_most(Real bound)
{
    return {.lower = -kInfinity, .upper = bound};
}

constexpr Program::Range exactly(Real bound)
{
    return {.lower = bound, .upper = bound};
}

inline const Program kPriced{
    .variables = {{.cost = -1.0, .range = kPositive, .column = {{0, 1.0}, {1, 1.0}}},
                  {.cost = -1.0, .range = kPositive, .column = {{0, 1.0}, {1, -1.0}}}},
    .rows = {{.range = {.lower = -6.0, .upper = 4.0}, .constant = -7.0},
             {.range = exactly(1.0), .constant = 2.0}},
};

simplex::Form form_of(const Program &program);
Residual residual_of(const Program &program, const simplex::Point &point);
void expect_optimal(const Program &program, const simplex::Outcome &outcome);
bool certifies(const Program &program, std::span<const Real> ray);

}
