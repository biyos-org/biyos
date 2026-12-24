#pragma once

#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "expr/forms/terms.hpp"
#include "model/model.hpp"
#include "presolve/reduction.hpp"

#include <span>
#include <vector>

namespace biyos::test
{

struct Line
{
    Real constant;
    std::vector<LinearTerm> terms;
    Real lower;
    Real upper;
};

Variable column(Real lower, Real upper) noexcept;
LinearTerm term(Index variable, Real coefficient) noexcept;
Line row(std::vector<LinearTerm> terms, Real lower, Real upper);
Model model_of(std::span<const Variable> columns, std::span<const Line> lines);
Tolerances tolerances_at(Real feastol);
presolve::Reduction reduction_of(const Model &model);

}
