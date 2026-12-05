#include "io/cbf/writer/rows.hpp"

#include "core/numbers.hpp"
#include "core/numeric/identical.hpp"
#include "core/numeric/zero.hpp"
#include "io/cbf/domains.hpp"
#include "io/cbf/writer/columns.hpp"
#include "io/cbf/writer/support.hpp"
#include "io/utils/refuse.hpp"
#include "model/model.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <utility>
#include <variant>
#include <vector>

namespace biyos::cbf
{

namespace
{

struct Piece
{
    Index key;
    Run run;
    std::vector<Row> rows;
};

bool exact_sum(Real a, Real b) noexcept
{
    const Real sum = a + b;
    const Real part = sum - a;
    return is_zero((a - (sum - part)) + (b - part));
}

Real shifted(Index constraint, Real constant, Real bound)
{
    if (is_zero(bound))
    {
        return constant;
    }
    const Real moved = constant - bound;
    if (!std::isfinite(moved))
    {
        refuse_part(kFormat, "constraint", constraint, "a bound that overflows the constant");
    }
    if (!exact_sum(constant, -bound))
    {
        refuse_part(kFormat, "constraint", constraint, "a bound the constant cannot take exactly");
    }
    return moved;
}

Piece single(Index key, Linear linear, Row row)
{
    return Piece{.key = key, .run = Run{.domain = linear, .size = 1, .cone = kNone}, .rows = {row}};
}

Row function_row(Index function, Real constant) noexcept
{
    return Row{.function = function, .variable = kNone, .constant = constant};
}

bool equal(Real lower, Real upper) noexcept
{
    return identical(lower, upper) || (is_zero(lower) && is_zero(upper));
}

void add_constraint(const Model &model, Index k, std::vector<Piece> &pieces)
{
    const Constraint &constraint = model.constraint(k);
    const Index f = constraint.function;
    const Real constant = model.constant(f);
    const bool lower = std::isfinite(constraint.lower);
    const bool upper = std::isfinite(constraint.upper);
    if (lower && upper && equal(constraint.lower, constraint.upper))
    {
        const Row row = function_row(f, shifted(k, constant, constraint.lower));
        pieces.push_back(single(f, Linear::Zero, row));
        return;
    }
    if (lower)
    {
        const Row row = function_row(f, shifted(k, constant, constraint.lower));
        pieces.push_back(single(f, Linear::Nonnegative, row));
    }
    if (upper)
    {
        const Row row = function_row(f, shifted(k, constant, constraint.upper));
        pieces.push_back(single(f, Linear::Nonpositive, row));
    }
    if (!lower && !upper)
    {
        pieces.push_back(single(f, Linear::Free, function_row(f, constant)));
    }
}

Domain domain_of(ConeKind kind) noexcept
{
    if (kind == ConeKind::Nonnegative)
    {
        return Linear::Nonnegative;
    }
    return Conic{kind, kNoTable};
}

void add_cone(const Model &model, Index cone, std::vector<Piece> &pieces)
{
    const auto functions = model.cone_functions(cone, cone + 1);
    const ConeKind kind = model.cone_kinds(cone, cone + 1).front();
    Piece piece{.key = functions.front(),
                .run = Run{.domain = domain_of(kind),
                           .size = to_index(functions.size()),
                           .cone = kind == ConeKind::Nonnegative ? kNone : cone},
                .rows = {}};
    for (const Index function : functions)
    {
        piece.rows.push_back(function_row(function, model.constant(function)));
    }
    pieces.push_back(std::move(piece));
}

Piece bound_piece(Index j, Linear linear, Real bound)
{
    const Row row{.function = kNone, .variable = j, .constant = -bound};
    return single(kNone, linear, row);
}

void add_bounds(Index j, const Variable &variable, std::vector<Piece> &pieces)
{
    const Linear domain = linear_of(variable);
    const bool lower = std::isfinite(variable.lower) && !is_zero(variable.lower);
    const bool upper = std::isfinite(variable.upper) && !is_zero(variable.upper);
    if (domain == Linear::Free && lower && upper && identical(variable.lower, variable.upper))
    {
        pieces.push_back(bound_piece(j, Linear::Zero, variable.lower));
        return;
    }
    if (lower)
    {
        pieces.push_back(bound_piece(j, Linear::Nonnegative, variable.lower));
    }
    if (upper)
    {
        pieces.push_back(bound_piece(j, Linear::Nonpositive, variable.upper));
    }
}

void append(Rows &rows, const Piece &piece)
{
    add_run(rows.runs, piece.run);
    rows.rows.insert(rows.rows.end(), piece.rows.begin(), piece.rows.end());
}

}

Rows rows_of(const Model &model, const Columns &columns)
{
    std::vector<Piece> pieces;
    for (Index k = 0; k < model.n_constraints(); ++k)
    {
        add_constraint(model, k, pieces);
    }
    const auto kinds = model.cone_kinds(0, model.n_cones());
    for (Index cone = 0; cone < model.n_cones(); ++cone)
    {
        if (!columns.conic[to_size(cone)] && kinds[to_size(cone)] != ConeKind::Semidefinite)
        {
            add_cone(model, cone, pieces);
        }
    }
    std::ranges::stable_sort(pieces, {}, &Piece::key);
    for (Index j = 0; j < model.n_variables(); ++j)
    {
        add_bounds(j, model.variable(j), pieces);
    }
    Rows rows;
    for (const Piece &piece : pieces)
    {
        append(rows, piece);
    }
    return rows;
}

}
