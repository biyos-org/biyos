#include "program.hpp"

#include "basis.hpp"
#include "core/basis/status.hpp"
#include "core/numbers.hpp"
#include "core/numeric/identical.hpp"
#include "corner.hpp"
#include "dense.hpp"
#include "linalg/lu/source.hpp"
#include "presolve/matrix.hpp"

#include <bit>
#include <cmath>
#include <cstddef>
#include <limits>
#include <optional>
#include <span>
#include <utility>
#include <vector>

namespace biyos::test
{

using basis::Status;
using presolve::Range;

namespace
{

constexpr Real kClose = 1e-9;

Index n_variables(const Program &program) noexcept
{
    return program.n() + program.m();
}

Partial factored(const Program &program, Mask mask)
{
    Basis basis = program.matrix;
    basis.chosen = members_of(mask);
    return partial_of(dense_of(basis));
}

bool regular(const Partial &partial)
{
    for (Index k = 0; k < partial.lu.size; ++k)
    {
        const Real pivot = std::abs(partial.lu.at(k, k));
        if (!(pivot > kClose))
        {
            return false;
        }
    }
    return true;
}

Status status_from(const Range &sides, bool upper) noexcept
{
    if (upper)
    {
        return Status::Upper;
    }
    return std::isinf(sides.lower) && std::isinf(sides.upper) ? Status::Zero : Status::Lower;
}

std::optional<std::vector<Status>> placed(const Program &program,
                                          Mask mask,
                                          Mask uppers,
                                          std::span<const Real> reduced)
{
    std::vector<Status> statuses(to_size(n_variables(program)), Status::Basic);
    Index place = 0;
    for (Index v = 0; v < n_variables(program); ++v)
    {
        if (holds(mask, v))
        {
            continue;
        }
        const Status status = status_from(program.sides[to_size(v)], holds(uppers, place++));
        if (!admits(program, v, status, reduced[to_size(v)]))
        {
            return std::nullopt;
        }
        statuses[to_size(v)] = status;
    }
    return statuses;
}

Corner corner_of(const Program &program,
                 std::span<const Status> statuses,
                 std::span<const Real> reduced)
{
    const std::size_t n = to_size(program.n());
    const std::span<const Status> columns = statuses.first(n);
    const std::span<const Status> rows = statuses.subspan(n);
    const std::span<const Real> z = reduced.first(n);
    const std::span<const Real> lambda = reduced.subspan(n);
    return {.lambda = std::vector(lambda.begin(), lambda.end()),
            .z = std::vector(z.begin(), z.end()),
            .rows = std::vector(rows.begin(), rows.end()),
            .columns = std::vector(columns.begin(), columns.end())};
}

void add_optima(const Program &program, Mask mask, std::vector<Optimum> &optima)
{
    const Partial partial = factored(program, mask);
    const std::vector<Index> basics = members_of(mask);
    const std::vector<Real> lambda = solve_dense_transposed(partial, costs_at(program, basics));
    const std::vector<Real> reduced = reduced_costs(program, lambda);
    for (Mask uppers = 0; uppers < Mask{1} << program.n(); ++uppers)
    {
        const std::optional<std::vector<Status>> statuses = placed(program, mask, uppers, reduced);
        if (!statuses)
        {
            continue;
        }
        std::vector<Real> values = resting_values(program, *statuses);
        const std::vector<Real> x = solve_dense(partial, right_side(program, values));
        for (std::size_t k = 0; k < basics.size(); ++k)
        {
            values[to_size(basics[k])] = x[k];
        }
        if (inside(program, values))
        {
            optima.push_back(
                {.corner = corner_of(program, *statuses, reduced), .values = std::move(values)});
        }
    }
}

}

Index Program::m() const noexcept
{
    return matrix.columns.height();
}

Index Program::n() const noexcept
{
    return matrix.columns.width();
}

bool holds(Mask mask, Index variable) noexcept
{
    return (mask >> variable & 1U) != 0;
}

std::vector<Index> members_of(Mask mask)
{
    std::vector<Index> members;
    for (Index v = 0; v < std::numeric_limits<Mask>::digits; ++v)
    {
        if (holds(mask, v))
        {
            members.push_back(v);
        }
    }
    return members;
}

std::vector<Status> statuses_of(const Corner &corner)
{
    std::vector<Status> statuses = corner.columns;
    statuses.insert(statuses.end(), corner.rows.begin(), corner.rows.end());
    return statuses;
}

Mask basics_of(const Corner &corner)
{
    Mask mask = 0;
    Mask bit = 1;
    for (const Status status : statuses_of(corner))
    {
        mask |= status == Status::Basic ? bit : 0;
        bit <<= 1;
    }
    return mask;
}

bool admits(const Program &program, Index variable, Status status, Real reduced)
{
    const Range &sides = program.sides[to_size(variable)];
    const bool either = identical(sides.lower, sides.upper);
    switch (status)
    {
    case Status::Basic:
        return std::abs(reduced) <= kClose;
    case Status::Lower:
        return std::isfinite(sides.lower) && (either || reduced >= -kClose);
    case Status::Upper:
        return std::isfinite(sides.upper) && (either || reduced <= kClose);
    case Status::Zero:
        return std::isinf(sides.lower) && std::isinf(sides.upper) && std::abs(reduced) <= kClose;
    }
    return false;
}

std::vector<Real> resting_values(const Program &program, std::span<const Status> statuses)
{
    std::vector<Real> values(statuses.size(), 0.0);
    for (std::size_t v = 0; v < statuses.size(); ++v)
    {
        if (statuses[v] == Status::Lower)
        {
            values[v] = program.sides[v].lower;
        }
        if (statuses[v] == Status::Upper)
        {
            values[v] = program.sides[v].upper;
        }
    }
    return values;
}

std::vector<Real> right_side(const Program &program, std::span<const Real> values)
{
    std::vector<Real> right(to_size(program.m()));
    for (Index i = 0; i < program.m(); ++i)
    {
        right[to_size(i)] = values[to_size(program.n() + i)] - program.constants[to_size(i)];
    }
    const linalg::Source source = program.matrix.source();
    for (Index j = 0; j < program.n(); ++j)
    {
        const std::span<const Index> rows = source.columns.column(j);
        const std::span<const Real> entries = linalg::column_values(source, j);
        for (std::size_t k = 0; k < rows.size(); ++k)
        {
            right[to_size(rows[k])] -= entries[k] * values[to_size(j)];
        }
    }
    return right;
}

std::vector<Real> costs_at(const Program &program, std::span<const Index> basics)
{
    std::vector<Real> costs;
    for (const Index v : basics)
    {
        costs.push_back(v < program.n() ? program.costs[to_size(v)] : 0.0);
    }
    return costs;
}

std::vector<Real> reduced_costs(const Program &program, std::span<const Real> lambda)
{
    std::vector<Real> reduced = program.costs;
    const linalg::Source source = program.matrix.source();
    for (Index j = 0; j < program.n(); ++j)
    {
        const std::span<const Index> rows = source.columns.column(j);
        const std::span<const Real> entries = linalg::column_values(source, j);
        for (std::size_t k = 0; k < rows.size(); ++k)
        {
            reduced[to_size(j)] -= entries[k] * lambda[to_size(rows[k])];
        }
    }
    reduced.insert(reduced.end(), lambda.begin(), lambda.end());
    return reduced;
}

bool inside(const Program &program, std::span<const Real> values)
{
    for (std::size_t v = 0; v < values.size(); ++v)
    {
        const Range &sides = program.sides[v];
        if (!(values[v] >= sides.lower - kClose && values[v] <= sides.upper + kClose))
        {
            return false;
        }
    }
    return true;
}

std::vector<Mask> regular_bases(const Program &program)
{
    std::vector<Mask> bases;
    for (Mask mask = 0; mask < Mask{1} << n_variables(program); ++mask)
    {
        if (std::popcount(mask) == program.m() && regular(factored(program, mask)))
        {
            bases.push_back(mask);
        }
    }
    return bases;
}

std::vector<Optimum> optima_of(const Program &program, std::span<const Mask> regular)
{
    std::vector<Optimum> optima;
    for (const Mask mask : regular)
    {
        if ((mask & program.basic) == program.basic && (mask & program.resting) == 0)
        {
            add_optima(program, mask, optima);
        }
    }
    return optima;
}

}
