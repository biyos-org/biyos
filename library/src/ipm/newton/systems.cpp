#include "ipm/newton/systems.hpp"

#include "core/numbers.hpp"
#include "ipm/form/form.hpp"
#include "ipm/newton/entries.hpp"
#include "ipm/newton/products.hpp"
#include "linalg/sparse/columns.hpp"
#include "linalg/sparse/pattern.hpp"

#include <cstddef>
#include <cstdint>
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
                           Entries border,
                           Index width,
                           Products &products)
{
    const Index rows = jacobian.height();
    linalg::Pattern pattern = products.pattern(jacobian, border, width);
    Entries slacks = slack_entries(members);
    Entries shifts = diagonal_entries(rows);
    std::vector<std::int8_t> signs(to_size(rows), 1);
    signs.resize(to_size(pattern.size()), -1);
    return {.slacks = std::move(slacks),
            .shifts = std::move(shifts),
            .border = std::move(border),
            .pattern = std::move(pattern),
            .signs = std::move(signs)};
}

}
