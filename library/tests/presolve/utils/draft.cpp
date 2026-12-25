#include "draft.hpp"

#include "basis.hpp"
#include "core/numbers.hpp"
#include "core/numeric/identical.hpp"
#include "core/numeric/limits.hpp"
#include "draws.hpp"
#include "expr/forms/terms.hpp"
#include "linalg/lu/source.hpp"
#include "lines.hpp"
#include "model/model.hpp"
#include "presolve/matrix.hpp"
#include "program.hpp"
#include "sides.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <utility>
#include <vector>

namespace biyos::test
{

using presolve::Matrix;
using presolve::Range;

namespace
{

constexpr Index kColumns = 4;
constexpr Index kRows = 5;
constexpr Index kGap = 3;
constexpr std::array<Real, 3> kCoefficients{0.5, 1.0, 2.0};

enum class Shape
{
    Fixed,
    Below,
    Above,
    Free,
    Boxed,
    Tight,
};

enum class Content
{
    Empty,
    Single,
    Double,
    Copy,
    Dense,
    Full,
};

constexpr std::array kShapes{Shape::Fixed,
                             Shape::Below,
                             Shape::Above,
                             Shape::Free,
                             Shape::Boxed,
                             Shape::Tight};
constexpr std::array kContents{Content::Empty,
                               Content::Single,
                               Content::Double,
                               Content::Copy,
                               Content::Dense,
                               Content::Full};

Real gap(Engine &engine)
{
    return below(engine, kGap);
}

Real coefficient(Engine &engine)
{
    const Index choice = below(engine, to_index(kCoefficients.size()));
    return signed_draw(engine, kCoefficients[to_size(choice)]);
}

Range range_around(Engine &engine, Real value)
{
    const Shape shape = kShapes[to_size(below(engine, to_index(kShapes.size())))];
    switch (shape)
    {
    case Shape::Fixed:
        return {.lower = value, .upper = value};
    case Shape::Below:
        return {.lower = -kInfinity, .upper = value + gap(engine)};
    case Shape::Above:
        return {.lower = value - gap(engine), .upper = kInfinity};
    case Shape::Free:
        return {.lower = -kInfinity, .upper = kInfinity};
    case Shape::Boxed:
        return {.lower = value - 1.0 - gap(engine), .upper = value + 1.0 + gap(engine)};
    case Shape::Tight:
        return {.lower = value, .upper = value + 1.0};
    }
    return {.lower = value, .upper = value};
}

std::vector<LinearTerm> drawn_terms(Engine &engine, Index n, Index count)
{
    std::vector<Index> variables = shuffled(engine, n);
    variables.resize(to_size((std::min)(count, n)));
    std::ranges::sort(variables);
    std::vector<LinearTerm> terms;
    for (const Index variable : variables)
    {
        terms.push_back(term(variable, coefficient(engine)));
    }
    return terms;
}

std::vector<LinearTerm> copied_terms(Engine &engine, const Draft &draft)
{
    if (draft.lines.empty())
    {
        return {};
    }
    const Index source = below(engine, to_index(draft.lines.size()));
    const Real ratio = coefficient(engine);
    std::vector<LinearTerm> terms = draft.lines[to_size(source)].terms;
    for (LinearTerm &entry : terms)
    {
        const Variable &variable = draft.columns[to_size(entry.variable)];
        const bool redrawn = identical(variable.lower, variable.upper) && below(engine, 2) == 0;
        entry.coefficient = redrawn ? coefficient(engine) : ratio * entry.coefficient;
    }
    return terms;
}

std::vector<LinearTerm> random_terms(Engine &engine, const Draft &draft)
{
    const Index n = to_index(draft.columns.size());
    const Content content = kContents[to_size(below(engine, to_index(kContents.size())))];
    switch (content)
    {
    case Content::Empty:
        return {};
    case Content::Single:
        return drawn_terms(engine, n, 1);
    case Content::Double:
        return drawn_terms(engine, n, 2);
    case Content::Copy:
        return copied_terms(engine, draft);
    case Content::Dense:
        return drawn_terms(engine, n, 3);
    case Content::Full:
        return drawn_terms(engine, n, n);
    }
    return {};
}

Line random_line(Engine &engine, const Draft &draft)
{
    Line line{.constant = below(engine, kGap) - 1.0,
              .terms = random_terms(engine, draft),
              .lower = 0.0,
              .upper = 0.0};
    Real activity = line.constant;
    for (const LinearTerm &entry : line.terms)
    {
        activity += entry.coefficient * draft.point[to_size(entry.variable)];
    }
    const Range sides = range_around(engine, activity);
    line.lower = sides.lower;
    line.upper = sides.upper;
    return line;
}

Real multiplier(Engine &engine, Real lower, Real upper)
{
    const bool active = below(engine, 2) == 0;
    const Real drawn = 1.0 + gap(engine);
    const Real size = active ? drawn : 0.0;
    const bool pressed = std::isinf(lower) || (std::isfinite(upper) && below(engine, 2) == 0);
    if (pressed)
    {
        return std::isfinite(upper) ? -size : 0.0;
    }
    return size;
}

std::vector<Real> bounded_costs(Engine &engine, const Draft &draft)
{
    std::vector<Real> costs;
    for (const Variable &variable : draft.columns)
    {
        costs.push_back(multiplier(engine, variable.lower, variable.upper));
    }
    for (const Line &line : draft.lines)
    {
        const Real lambda = multiplier(engine, line.lower, line.upper);
        for (const LinearTerm &entry : line.terms)
        {
            costs[to_size(entry.variable)] += lambda * entry.coefficient;
        }
    }
    return costs;
}

Program framed(const Draft &draft)
{
    std::vector<Column> columns(draft.columns.size());
    std::vector<Real> constants;
    for (std::size_t i = 0; i < draft.lines.size(); ++i)
    {
        constants.push_back(draft.lines[i].constant);
        for (const LinearTerm &entry : draft.lines[i].terms)
        {
            columns[to_size(entry.variable)].push_back(
                {.row = to_index(i), .value = entry.coefficient});
        }
    }
    Program program{.matrix = basis_of(to_index(draft.lines.size()), columns, {}),
                    .costs = draft.costs,
                    .constants = std::move(constants),
                    .sides = {}};
    program.matrix.logical = linalg::Logical::Negated;
    return program;
}

Real side_used(Real used, Real presolved, Real own) noexcept
{
    return identical(used, presolved) ? own : used;
}

}

Draft random_draft(Engine &engine)
{
    Draft draft;
    const Index n = 1 + below(engine, kColumns);
    const Index m = 1 + below(engine, kRows);
    for (Index j = 0; j < n; ++j)
    {
        const Real value = gap(engine) - 1.0;
        const Range box = range_around(engine, value);
        draft.point.push_back(value);
        draft.columns.push_back(column(box.lower, box.upper));
    }
    for (Index i = 0; i < m; ++i)
    {
        draft.lines.push_back(random_line(engine, draft));
    }
    draft.costs = bounded_costs(engine, draft);
    return draft;
}

Sides node_of(Engine &engine, const Draft &draft, const Matrix &matrix)
{
    Sides node = sides_of(matrix);
    for (std::size_t j = 0; j < draft.point.size(); ++j)
    {
        if (below(engine, 3) == 0)
        {
            node.lower[j] = draft.point[j];
        }
        if (below(engine, 3) == 0)
        {
            node.upper[j] = draft.point[j];
        }
    }
    return node;
}

Program given(const Draft &draft, const Matrix &matrix, const Sides &used)
{
    Program program = framed(draft);
    for (std::size_t j = 0; j < draft.columns.size(); ++j)
    {
        const presolve::Bounds &bounds = matrix.column(to_index(j)).bounds;
        const Variable &own = draft.columns[j];
        program.sides.push_back({.lower = side_used(used.lower[j], bounds.lower, own.lower),
                                 .upper = side_used(used.upper[j], bounds.upper, own.upper)});
    }
    for (const Line &line : draft.lines)
    {
        program.sides.push_back({.lower = line.lower, .upper = line.upper});
    }
    return program;
}

Program presolved(const Draft &draft, const Matrix &matrix, const Sides &used)
{
    Program program = framed(draft);
    Mask bit = 1;
    for (std::size_t j = 0; j < draft.columns.size(); ++j, bit <<= 1)
    {
        program.sides.push_back({.lower = used.lower[j], .upper = used.upper[j]});
        program.resting |= matrix.column(to_index(j)).booked ? bit : 0;
    }
    for (Index i = 0; i < matrix.n_rows(); ++i, bit <<= 1)
    {
        const presolve::Row &row = matrix.row(i);
        const Range open{.lower = -kInfinity, .upper = kInfinity};
        const Range sides{.lower = row.bounds.lower, .upper = row.bounds.upper};
        program.sides.push_back(row.kept ? sides : open);
        program.basic |= row.kept ? 0 : bit;
    }
    return program;
}

}
