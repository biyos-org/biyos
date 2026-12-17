#include "ipm/newton/systems.hpp"

#include "core/numbers.hpp"
#include "ipm/form/form.hpp"
#include "ipm/newton/border.hpp"
#include "ipm/newton/entries.hpp"
#include "linalg/sparse/columns.hpp"
#include "linalg/sparse/pattern.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <utility>
#include <vector>

namespace biyos::ipm::newton
{

namespace
{

std::vector<std::int8_t> signs_of(Counts counts)
{
    std::vector<std::int8_t> signs(to_size(counts.variables + counts.slacks), 1);
    signs.resize(signs.size() + to_size(counts.rows), -1);
    return signs;
}

Entries product_entries(const linalg::Columns &jacobian, std::span<const Index> columns)
{
    Entries entries;
    for (const Index j : columns)
    {
        const std::span<const Index> rows = jacobian.column(j);
        for (std::size_t a = 0; a < rows.size(); ++a)
        {
            for (std::size_t b = 0; b <= a; ++b)
            {
                entries.push_back(lower(rows[a], rows[b]));
            }
        }
    }
    return entries;
}

Entries slack_entries(std::span<const Index> members)
{
    Entries entries;
    for (const Index row : members)
    {
        entries.push_back({.row = row, .column = row});
    }
    return entries;
}

}

AugmentedSystem augmented_system(const Form &form, Entries scaling)
{
    const Counts counts = form.counts();
    const Index primal = counts.variables + counts.slacks;
    const Index size = primal + counts.rows;
    Entries hessian = hessian_entries(form.hessian_pattern());
    Entries jacobian = jacobian_entries(form.jacobian_pattern(), primal);
    Entries members = member_entries(form.layout().rows.members, counts.variables, primal);
    Entries diagonal = diagonal_entries(size);
    linalg::Pattern pattern = pattern_of(size, {hessian, jacobian, members, scaling, diagonal});
    return {.hessian = std::move(hessian),
            .jacobian = std::move(jacobian),
            .members = std::move(members),
            .scaling = std::move(scaling),
            .diagonal = std::move(diagonal),
            .pattern = std::move(pattern),
            .signs = signs_of(counts)};
}

NormalSystem normal_system(const linalg::Columns &jacobian,
                           std::span<const Index> members,
                           Border &border,
                           std::optional<Index> threshold)
{
    const Index rows = jacobian.height();
    Entries bordered = border.prepare(jacobian, threshold);
    Entries products = product_entries(jacobian, border.sparse());
    Entries slacks = slack_entries(members);
    Entries shifts = diagonal_entries(rows);
    const Index size = rows + border.width();
    linalg::Pattern pattern = pattern_of(size, {products, slacks, shifts, bordered});
    std::vector<std::int8_t> signs(to_size(rows), 1);
    signs.resize(to_size(size), -1);
    return {.products = std::move(products),
            .slacks = std::move(slacks),
            .shifts = std::move(shifts),
            .border = std::move(bordered),
            .pattern = std::move(pattern),
            .signs = std::move(signs)};
}

}
