#include "solver/nlp/build/lowering.hpp"

#include "cones/kinds.hpp"
#include "core/numbers.hpp"
#include "core/numeric/identical.hpp"
#include "core/numeric/limits.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/numeric/zero.hpp"
#include "expr/forms/terms.hpp"
#include "ipm/form/problem.hpp"
#include "model/model.hpp"
#include "model/parts/attributes/records.hpp"
#include "model/utils/linear.hpp"
#include "solver/mpcc/lift.hpp"
#include "solver/nlp/build/records.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <optional>
#include <span>
#include <utility>
#include <vector>

namespace biyos::solver::nlp
{

namespace
{

Records model_variables(const Model &model)
{
    Records records;
    for (Index j = 0; j < model.n_variables(); ++j)
    {
        const Variable &variable = model.variable(j);
        const Band own = band_of(model.tolerance_of(Family::Variable, j));
        add(records, variable.lower, variable.upper, own);
    }
    return records;
}

struct Term
{
    Index variable = 0;
    Real coefficient = 0.0;
    Real root = 0.0;
};

struct Lowering
{
    const Model &model;
    std::vector<bool> affine;
    Index first = 0;
    Lowered lowered;
};

Real root_of(Real coefficient, Real constant) noexcept
{
    return is_zero(constant) ? 0.0 : -constant / coefficient;
}

std::optional<Term> term_of(const Lowering &lowering, Index function)
{
    const Model &model = lowering.model;
    if (!lowering.affine[to_size(function)])
    {
        return std::nullopt;
    }
    std::optional<Term> found;
    for (const LinearTerm &term : model.linear_terms(function, function + 1))
    {
        if (is_zero(term.coefficient))
        {
            continue;
        }
        if (found)
        {
            return std::nullopt;
        }
        const Real root = root_of(term.coefficient, model.constant(function));
        found = Term{.variable = term.variable, .coefficient = term.coefficient, .root = root};
    }
    return found && std::isfinite(found->root) ? found : std::nullopt;
}

Index add_row(Lowering &lowering, Index function, Real lower, Band own)
{
    Lowered &lowered = lowering.lowered;
    const Index row = lowering.first + to_index(lowered.functions.size());
    lowered.functions.push_back(function);
    add(lowered.rows, lower, kInfinity, own);
    return row;
}

void tighten(Records &variables, const Term &term)
{
    const std::size_t j = to_size(term.variable);
    if (term.coefficient > 0.0)
    {
        variables.lower[j] = (std::max)(variables.lower[j], term.root);
    }
    else
    {
        variables.upper[j] = (std::min)(variables.upper[j], term.root);
    }
}

Band cone_band(const Model &model, Index k)
{
    return band_of(model.tolerance_of(Family::Cone, k));
}

bool lowers(const Model &model, Index k)
{
    return orthant(model.cone_kinds(k, k + 1).front(),
                   model.cone_functions(k, k + 1).size(),
                   model.cone_parameters(k, k + 1).size());
}

void lower_orthant(Lowering &lowering, Index k)
{
    const Band own = cone_band(lowering.model, k);
    for (const Index function : lowering.model.cone_functions(k, k + 1))
    {
        if (const std::optional<Term> term = term_of(lowering, function))
        {
            tighten(lowering.lowered.variables, *term);
        }
        else
        {
            add_row(lowering, function, 0.0, own);
        }
    }
}

bool pinned_at(const Records &variables, Index j) noexcept
{
    return pinned(variables.lower[to_size(j)], variables.upper[to_size(j)]);
}

ipm::Member member_of(Lowering &lowering, Index function, Band own)
{
    const std::optional<Term> term = term_of(lowering, function);
    if (term && !pinned_at(lowering.lowered.variables, term->variable))
    {
        return {.carrier = ipm::Carrier::Variable,
                .index = term->variable,
                .sign = term->coefficient,
                .offset = term->root};
    }
    const Index row = add_row(lowering, function, -kInfinity, own);
    return {.carrier = ipm::Carrier::Row, .index = row, .sign = 1.0, .offset = 0.0};
}

ipm::Conic conic_of(Lowering &lowering, Index k)
{
    const Model &model = lowering.model;
    const Band own = cone_band(model, k);
    const std::span<const Real> parameters = model.cone_parameters(k, k + 1);
    ipm::Conic cone{.kind = model.cone_kinds(k, k + 1).front(),
                    .parameters = {parameters.begin(), parameters.end()},
                    .members = {}};
    for (const Index function : model.cone_functions(k, k + 1))
    {
        cone.members.push_back(member_of(lowering, function, own));
    }
    return cone;
}

}

Lowered lowered_of(const Model &model, const mpcc::Lift &lift)
{
    Lowering lowering{
        .model = model,
        .affine = affine_functions(model),
        .first = model.n_constraints() + to_index(lift.rows.size()),
        .lowered = {.variables = model_variables(model), .rows = {}, .functions = {}, .cones = {}}};
    for (Index k = 0; k < model.n_cones(); ++k)
    {
        if (lowers(model, k))
        {
            lower_orthant(lowering, k);
        }
    }
    for (Index k = 0; k < model.n_cones(); ++k)
    {
        if (!lowers(model, k))
        {
            lowering.lowered.cones.push_back(conic_of(lowering, k));
        }
    }
    return std::move(lowering.lowered);
}

}
