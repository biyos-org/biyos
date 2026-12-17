#include "ipm/newton/border.hpp"

#include "core/numbers.hpp"
#include "core/options/lookup.hpp"
#include "core/options/options.hpp"
#include "ipm/newton/constraints.hpp"
#include "ipm/newton/entries.hpp"
#include "linalg/quotient/elimination.hpp"
#include "linalg/sparse/columns.hpp"

#include <cmath>
#include <cstddef>
#include <optional>
#include <span>

namespace biyos::ipm::newton
{

std::optional<Index> threshold_of(const Lookup &lookup)
{
    const int dense = lookup.get_int(Option::KktDense);
    if (dense < 0)
    {
        return std::nullopt;
    }
    return dense;
}

Entries Border::prepare(const linalg::Columns &jacobian, std::optional<Index> threshold)
{
    const Index limit = threshold.value_or(linalg::quotient::dense_of(jacobian.height()));
    sparse_.clear();
    dense_.clear();
    for (Index j = 0; j < jacobian.width(); ++j)
    {
        const bool dense = to_index(jacobian.column(j).size()) > limit;
        (dense ? dense_ : sparse_).push_back(j);
    }
    Entries entries;
    for (std::size_t t = 0; t < dense_.size(); ++t)
    {
        const Index row = jacobian.height() + to_index(t);
        for (const Index i : jacobian.column(dense_[t]))
        {
            entries.push_back(lower(row, i));
        }
        entries.push_back({.row = row, .column = row});
    }
    return entries;
}

void Border::add(std::span<const Offset> slots,
                 const Constraints &constraints,
                 std::span<const Real> pivots,
                 std::span<Real> values) const noexcept
{
    const linalg::Columns &jacobian = constraints.jacobian();
    std::size_t at = 0;
    for (const Index j : dense_)
    {
        const std::size_t start = to_size(jacobian.starts()[to_size(j)]);
        const std::span<const Real> column =
            constraints.values().subspan(start, jacobian.column(j).size());
        const Real root = std::sqrt(pivots[to_size(j)]);
        for (const Real value : column)
        {
            values[to_size(slots[at++])] += value / root;
        }
        values[to_size(slots[at++])] -= 1.0;
    }
}

Index Border::width() const noexcept
{
    return to_index(dense_.size());
}

std::span<const Index> Border::sparse() const noexcept
{
    return sparse_;
}

}
