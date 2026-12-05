#include "io/cbf/writer/columns.hpp"

#include "core/numbers.hpp"
#include "core/numeric/identical.hpp"
#include "core/numeric/zero.hpp"
#include "io/cbf/domains.hpp"
#include "io/cbf/writer/matrices/variables.hpp"
#include "model/model.hpp"

#include <cmath>
#include <cstddef>
#include <span>
#include <variant>
#include <vector>

namespace biyos::cbf
{

namespace
{

bool unbounded(const Variable &variable) noexcept
{
    return std::isinf(variable.lower) && std::isinf(variable.upper);
}

bool listed(VariableKind kind) noexcept
{
    return kind == VariableKind::Continuous || kind == VariableKind::Integer;
}

Index lone_variable(const Model &model, Index function)
{
    const auto terms = model.linear_terms(function, function + 1);
    if (terms.size() != 1 || !identical(terms.front().coefficient, 1.0) ||
        !identical(model.constant(function), 0.0))
    {
        return kNone;
    }
    return terms.front().variable;
}

bool spans(const Model &model, Index cone, Index first, const std::vector<Index> &owner)
{
    const auto functions = model.cone_functions(cone, cone + 1);
    for (std::size_t k = 0; k < functions.size(); ++k)
    {
        const Index j = lone_variable(model, functions[k]);
        if (j != first + to_index(k) || owner[to_size(j)] != kNone)
        {
            return false;
        }
        const Variable &variable = model.variable(j);
        if (!unbounded(variable) || !listed(variable.kind))
        {
            return false;
        }
    }
    return true;
}

bool eligible(ConeKind kind) noexcept
{
    return kind != ConeKind::Nonnegative && kind != ConeKind::Semidefinite;
}

void claim(const Model &model, Index cone, std::vector<Index> &owner)
{
    const auto functions = model.cone_functions(cone, cone + 1);
    const Index first = lone_variable(model, functions.front());
    if (first == kNone || !spans(model, cone, first, owner))
    {
        return;
    }
    for (std::size_t k = 0; k < functions.size(); ++k)
    {
        owner[to_size(first) + k] = cone;
    }
}

bool joins(const std::vector<Run> &runs, const Run &run)
{
    if (runs.empty() || runs.back().cone != kNone || run.cone != kNone)
    {
        return false;
    }
    return std::get<Linear>(runs.back().domain) == std::get<Linear>(run.domain);
}

}

void add_run(std::vector<Run> &runs, const Run &run)
{
    if (joins(runs, run))
    {
        runs.back().size += run.size;
        return;
    }
    runs.push_back(run);
}

Linear linear_of(const Variable &variable) noexcept
{
    if (is_zero(variable.lower) && is_zero(variable.upper))
    {
        return Linear::Zero;
    }
    if (is_zero(variable.lower))
    {
        return Linear::Nonnegative;
    }
    return is_zero(variable.upper) ? Linear::Nonpositive : Linear::Free;
}

bool in_matrix(const Columns &columns, Index variable) noexcept
{
    return variable >= columns.scalars;
}

Columns columns_of(const Model &model)
{
    std::vector<Index> owner(to_size(model.n_variables()), kNone);
    const auto kinds = model.cone_kinds(0, model.n_cones());
    for (Index cone = 0; cone < model.n_cones(); ++cone)
    {
        if (eligible(kinds[to_size(cone)]))
        {
            claim(model, cone, owner);
        }
    }
    Columns columns{.runs = {},
                    .conic = std::vector<bool>(kinds.size(), false),
                    .matrix_variables = claim_matrix_variables(model, owner),
                    .scalars = model.n_variables()};
    for (const MatrixVariable &matrix : columns.matrix_variables)
    {
        columns.conic[to_size(matrix.cone)] = true;
    }
    if (!columns.matrix_variables.empty())
    {
        columns.scalars = columns.matrix_variables.front().first;
    }
    for (Index j = 0; j < columns.scalars;)
    {
        const Index cone = owner[to_size(j)];
        if (cone == kNone)
        {
            add_run(columns.runs,
                    Run{.domain = linear_of(model.variable(j)), .size = 1, .cone = kNone});
            ++j;
            continue;
        }
        const auto size = to_index(model.cone_functions(cone, cone + 1).size());
        columns.runs.push_back(
            Run{.domain = Conic{kinds[to_size(cone)], kNoTable}, .size = size, .cone = cone});
        columns.conic[to_size(cone)] = true;
        j += size;
    }
    return columns;
}

}
