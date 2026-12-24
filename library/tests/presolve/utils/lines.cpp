#include "lines.hpp"

#include "core/env/env.hpp"
#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/options/lookup.hpp"
#include "core/options/options.hpp"
#include "expr/forms/terms.hpp"
#include "model/model.hpp"
#include "presolve/matrix.hpp"
#include "presolve/reduction.hpp"

#include <optional>
#include <span>
#include <utility>
#include <vector>

namespace biyos::test
{

Variable column(Real lower, Real upper) noexcept
{
    return {.kind = VariableKind::Continuous, .lower = lower, .upper = upper};
}

LinearTerm term(Index variable, Real coefficient) noexcept
{
    return {.variable = variable, .coefficient = coefficient};
}

Line row(std::vector<LinearTerm> terms, Real lower, Real upper)
{
    return {.constant = 0.0, .terms = std::move(terms), .lower = lower, .upper = upper};
}

Model model_of(std::span<const Variable> columns, std::span<const Line> lines)
{
    Model model;
    model.add_variables(columns);
    std::vector<Real> constants;
    std::vector<Offset> starts{0};
    std::vector<LinearTerm> terms;
    std::vector<Constraint> constraints;
    for (const Line &line : lines)
    {
        const auto function = to_index(constants.size());
        constants.push_back(line.constant);
        terms.insert(terms.end(), line.terms.begin(), line.terms.end());
        starts.push_back(to_offset(terms.size()));
        constraints.push_back({.function = function, .lower = line.lower, .upper = line.upper});
    }
    model.add_functions(constants, starts, std::move(terms));
    model.add_constraints(constraints);
    return model;
}

Tolerances tolerances_at(Real feastol)
{
    Env env;
    Options options(env);
    options.set_double(Option::FeasAbs, feastol);
    options.set_double(Option::FeasRel, feastol);
    return Tolerances(Lookup(options));
}

presolve::Reduction reduction_of(const Model &model)
{
    return {.matrix = presolve::Matrix(model), .steps = {}, .conflict = std::nullopt};
}

}
