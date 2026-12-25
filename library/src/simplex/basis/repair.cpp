#include "simplex/basis/repair.hpp"

#include "core/env/error.hpp"
#include "core/text/text.hpp"
#include "linalg/sparse/columns.hpp"

#include <string>
#include <utility>

namespace biyos::simplex
{

namespace
{

using basis::Status;
using linalg::Columns;

[[noreturn]] void refuse(const std::string &reason)
{
    throw Error(ErrorKind::Internal, "basis repair", reason);
}

Status nearest(Real lower, Real upper, Real value) noexcept
{
    switch (kind_of(lower, upper))
    {
    case Kind::Fixed:
    case Kind::Lower:
        return Status::Lower;
    case Kind::Upper:
        return Status::Upper;
    case Kind::Free:
        return Status::Zero;
    case Kind::Boxed:
        return upper - value < value - lower ? Status::Upper : Status::Lower;
    }
    return Status::Lower;
}

Status fit(Real lower, Real upper, std::optional<Status> given) noexcept
{
    const bool sided = given == Status::Lower || given == Status::Upper;
    if (given == Status::Basic || (sided && kind_of(lower, upper) == Kind::Boxed))
    {
        return *given;
    }
    return nearest(lower, upper, 0.0);
}

Status resting(const Bounds &bounds, std::span<const Real> values, std::size_t j) noexcept
{
    const Real value = values.empty() ? 0.0 : values[j];
    return nearest(bounds.lower[j], bounds.upper[j], value);
}

void check_sizes(const Bounds &bounds, std::span<const Real> values, std::size_t variables)
{
    if (bounds.lower.size() != variables || bounds.upper.size() != variables)
    {
        refuse(text_of(variables) + " statuses do not match the bounds");
    }
    if (!values.empty() && values.size() != variables)
    {
        refuse(text_of(values.size()) + " values for " + text_of(variables) + " statuses");
    }
}

}

Basis fitted(const Bounds &bounds, Index rows, const Start &start)
{
    const std::size_t variables = start.statuses.size();
    check_sizes(bounds, start.values, variables);
    std::vector<Status> statuses(variables);
    Index basics = 0;
    for (std::size_t j = 0; j < variables; ++j)
    {
        statuses[j] = fit(bounds.lower[j], bounds.upper[j], start.statuses[j]);
        basics += statuses[j] == Status::Basic ? 1 : 0;
    }
    for (std::size_t j = variables; j-- > 0 && basics > rows;)
    {
        if (statuses[j] == Status::Basic)
        {
            statuses[j] = resting(bounds, start.values, j);
            --basics;
        }
    }
    return Basis(rows, std::move(statuses));
}

std::vector<Swap> repair(Basis &basis,
                         const linalg::Deficiency &deficiency,
                         const Bounds &bounds,
                         std::span<const Real> values)
{
    check_sizes(bounds, values, basis.statuses().size());
    std::vector<Swap> swaps;
    swaps.reserve(deficiency.rejected.size());
    for (std::size_t k = 0; k < deficiency.rejected.size(); ++k)
    {
        const Index position = deficiency.rejected[k];
        const Index rejected = basis.header()[to_size(position)];
        const Index logical = basis.logical(deficiency.unpivoted[k]);
        if (rejected == kVacant)
        {
            basis.fill(position, logical);
        }
        else
        {
            const Status leaving = resting(bounds, values, to_size(rejected));
            basis.exchange({.position = position, .entering = logical, .leaving = leaving});
        }
        swaps.push_back({.position = position, .rejected = rejected, .logical = logical});
    }
    return swaps;
}

Padded padded(const Columns &pattern, std::span<const Index> header)
{
    const Index empty = pattern.width();
    std::vector<Offset> starts(pattern.starts().begin(), pattern.starts().end());
    starts.push_back(pattern.entries());
    std::vector<Index> rows(pattern.rows().begin(), pattern.rows().end());
    std::vector<Index> chosen;
    chosen.reserve(header.size());
    for (const Index j : header)
    {
        const Index shifted = j < empty ? j : j + 1;
        chosen.push_back(j == kVacant ? empty : shifted);
    }
    return Padded{.pattern = Columns(pattern.height(), std::move(starts), std::move(rows)),
                  .chosen = std::move(chosen)};
}

}
