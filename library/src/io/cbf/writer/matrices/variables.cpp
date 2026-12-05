#include "io/cbf/writer/matrices/variables.hpp"

#include "core/numbers.hpp"
#include "core/numeric/identical.hpp"
#include "core/triangle/triangle.hpp"
#include "expr/forms/terms.hpp"
#include "io/cbf/coordinates.hpp"
#include "io/cbf/writer/columns.hpp"
#include "model/model.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

namespace biyos::cbf
{

namespace
{

using triangle::Cell;

struct Uses
{
    std::vector<Index> count;
    std::vector<bool> exact;
};

std::vector<Index> occurrences(const Model &model)
{
    std::vector<Index> count(to_size(model.n_variables()), 0);
    const auto kinds = model.cone_kinds(0, model.n_cones());
    for (Index cone = 0; cone < model.n_cones(); ++cone)
    {
        if (kinds[to_size(cone)] != ConeKind::Semidefinite)
        {
            continue;
        }
        for (const Index function : model.cone_functions(cone, cone + 1))
        {
            for (const LinearTerm &term : model.linear_terms(function, function + 1))
            {
                ++count[to_size(term.variable)];
            }
        }
    }
    return count;
}

std::vector<bool> exact_halves(const Model &model)
{
    std::vector<bool> exact(to_size(model.n_variables()), true);
    for (const LinearTerm &term : model.linear_terms(0, model.n_functions()))
    {
        if (!halvable(term.coefficient))
        {
            exact[to_size(term.variable)] = false;
        }
    }
    return exact;
}

bool lone(const Model &model, Index j, const std::vector<Index> &owner, const Uses &uses)
{
    const Variable &variable = model.variable(j);
    return owner[to_size(j)] == kNone && uses.count[to_size(j)] == 1 &&
           variable.kind == VariableKind::Continuous && std::isinf(variable.lower) &&
           std::isinf(variable.upper);
}

Index cell_variable(const Model &model, Index function, Cell cell)
{
    const auto terms = model.linear_terms(function, function + 1);
    if (terms.size() != 1 || !identical(terms.front().coefficient, triangle::scaled(cell, 1.0)) ||
        !identical(model.constant(function), 0.0))
    {
        return kNone;
    }
    return terms.front().variable;
}

bool fits(const Model &model, Index j, Cell cell, const std::vector<Index> &owner, const Uses &uses)
{
    return lone(model, j, owner, uses) && (triangle::diagonal(cell) || uses.exact[to_size(j)]);
}

Index first_of(const Model &model, Index cone, const std::vector<Index> &owner, const Uses &uses)
{
    const auto functions = model.cone_functions(cone, cone + 1);
    const Index first = cell_variable(model, functions.front(), Cell{.row = 0, .column = 0});
    Index expected = first;
    auto function = functions.begin();
    for (const Cell cell : triangle::Cells(order_in(model, cone)))
    {
        const Index j = cell_variable(model, *function, cell);
        if (first == kNone || j != expected || !fits(model, j, cell, owner, uses))
        {
            return kNone;
        }
        ++function;
        ++expected;
    }
    return first;
}

}

Index order_in(const Model &model, Index cone)
{
    return triangle::order_of(to_offset(model.cone_functions(cone, cone + 1).size()));
}

std::vector<MatrixVariable> claim_matrix_variables(const Model &model, std::vector<Index> &owner)
{
    const Uses uses{.count = occurrences(model), .exact = exact_halves(model)};
    const auto kinds = model.cone_kinds(0, model.n_cones());
    std::vector<MatrixVariable> candidates;
    for (Index cone = 0; cone < model.n_cones(); ++cone)
    {
        const Index first = kinds[to_size(cone)] == ConeKind::Semidefinite
                                ? first_of(model, cone, owner, uses)
                                : kNone;
        if (first != kNone)
        {
            candidates.push_back(
                MatrixVariable{.cone = cone, .first = first, .order = order_in(model, cone)});
        }
    }
    std::ranges::sort(candidates, std::ranges::greater{}, &MatrixVariable::first);
    std::vector<MatrixVariable> matrices;
    Index end = model.n_variables();
    for (const MatrixVariable &matrix : candidates)
    {
        if (matrix.first + static_cast<Index>(triangle::n_cells(matrix.order)) != end)
        {
            break;
        }
        matrices.push_back(matrix);
        end = matrix.first;
    }
    std::ranges::reverse(matrices);
    for (const MatrixVariable &matrix : matrices)
    {
        std::fill_n(owner.begin() + matrix.first, triangle::n_cells(matrix.order), matrix.cone);
    }
    return matrices;
}

}
