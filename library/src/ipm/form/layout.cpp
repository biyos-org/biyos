#include "ipm/form/layout.hpp"

#include "core/numbers.hpp"
#include "core/numeric/identical.hpp"
#include "ipm/form/problem.hpp"
#include "linalg/sparse/columns.hpp"
#include "linalg/sparse/pattern.hpp"

#include <cstddef>
#include <optional>
#include <span>
#include <utility>
#include <vector>

namespace biyos::ipm
{

namespace
{

Subset subset_of(const Bounds &bounds)
{
    Subset subset;
    subset.slots.assign(bounds.lower.size(), kNone);
    for (std::size_t i = 0; i < bounds.lower.size(); ++i)
    {
        if (!pinned(bounds.lower[i], bounds.upper[i]))
        {
            subset.slots[i] = to_index(subset.members.size());
            subset.members.push_back(to_index(i));
        }
    }
    return subset;
}

}

Layout layout_of(const Problem &problem)
{
    return {.variables = subset_of(problem.variable_bounds()),
            .rows = subset_of(problem.row_bounds())};
}

Reduced<linalg::Columns> reduce_jacobian(const linalg::Columns &jacobian, const Subset &variables)
{
    std::vector<Offset> starts{0};
    std::vector<Index> rows;
    std::vector<Offset> positions;
    for (const Index j : variables.members)
    {
        const Offset end = jacobian.starts()[to_size(j) + 1];
        for (Offset p = jacobian.starts()[to_size(j)]; p < end; ++p)
        {
            rows.push_back(jacobian.rows()[to_size(p)]);
            positions.push_back(p);
        }
        starts.push_back(to_offset(rows.size()));
    }
    return {.pattern = linalg::Columns(jacobian.height(), std::move(starts), std::move(rows)),
            .positions = std::move(positions)};
}

std::optional<Reduced<linalg::Pattern>> reduce_hessian(const linalg::Pattern &hessian,
                                                       const Subset &variables)
{
    if (variables.members.size() == variables.slots.size())
    {
        return std::nullopt;
    }
    std::vector<Offset> starts{0};
    std::vector<Index> rows;
    std::vector<Offset> positions;
    for (const Index j : variables.members)
    {
        const Offset end = hessian.starts()[to_size(j) + 1];
        for (Offset p = hessian.starts()[to_size(j)]; p < end; ++p)
        {
            const Index slot = variables.slots[to_size(hessian.rows()[to_size(p)])];
            if (slot != kNone)
            {
                rows.push_back(slot);
                positions.push_back(p);
            }
        }
        starts.push_back(to_offset(rows.size()));
    }
    linalg::Pattern pattern(to_index(variables.members.size()), std::move(starts), std::move(rows));
    return Reduced<linalg::Pattern>{.pattern = std::move(pattern),
                                    .positions = std::move(positions)};
}

void expand(const Subset &subset,
            std::span<const Real> reduced,
            std::span<const Real> fixed,
            std::span<Real> full) noexcept
{
    for (std::size_t i = 0; i < full.size(); ++i)
    {
        const Index slot = subset.slots[i];
        full[i] = slot == kNone ? fixed[i] : reduced[to_size(slot)];
    }
}

void reduce(const Subset &subset, std::span<const Real> full, std::span<Real> reduced) noexcept
{
    for (std::size_t k = 0; k < reduced.size(); ++k)
    {
        reduced[k] = full[to_size(subset.members[k])];
    }
}

}
