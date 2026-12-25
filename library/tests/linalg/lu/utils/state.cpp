#include "state.hpp"

#include "core/numeric/identical.hpp"

#include <algorithm>

namespace biyos::test
{

bool same(std::span<const Real> a, std::span<const Real> b)
{
    return std::ranges::equal(a, b, identical);
}

namespace
{

using linalg::lu::Etas;
using linalg::lu::indices_of;
using linalg::lu::Link;
using linalg::lu::Triangle;
using linalg::lu::Upper;
using linalg::lu::values_of;

bool same_links(std::span<const Link> a, std::span<const Link> b)
{
    const auto equal = [](Link x, Link y) { return x.index == y.index && x.slot == y.slot; };
    return std::ranges::equal(a, b, equal);
}

bool same_rows(const Upper &a, const Upper &b)
{
    for (std::size_t k = 0; k < a.diagonal.size(); ++k)
    {
        const Index step = to_index(k);
        if (!same_links(a.rows.at<Link>(step), b.rows.at<Link>(step)) ||
            !same(a.rows.at<Real>(step), b.rows.at<Real>(step)))
        {
            return false;
        }
    }
    return true;
}

bool same_columns(const Upper &a, const Upper &b)
{
    for (std::size_t p = 0; p < a.steps.size(); ++p)
    {
        if (!same_links(a.columns.at<Link>(to_index(p)), b.columns.at<Link>(to_index(p))))
        {
            return false;
        }
    }
    return true;
}

bool same_upper(const Upper &a, const Upper &b)
{
    const bool shape = a.steps == b.steps && a.order == b.order && a.ranks == b.ranks &&
                       a.entries == b.entries && same(a.diagonal, b.diagonal);
    return shape && same_rows(a, b) && same_columns(a, b);
}

bool same_etas(const Etas &a, const Etas &b)
{
    if (a.steps != b.steps)
    {
        return false;
    }
    for (std::size_t e = 0; e < a.steps.size(); ++e)
    {
        const Index eta = to_index(e);
        if (!std::ranges::equal(indices_of(a.file, eta), indices_of(b.file, eta)) ||
            !same(values_of(a.file, eta), values_of(b.file, eta)))
        {
            return false;
        }
    }
    return true;
}

bool same_triangle(const Triangle &a, const Triangle &b)
{
    return a.starts == b.starts && a.indices == b.indices && same(a.values, b.values);
}

bool linked_rows(const Upper &upper)
{
    for (std::size_t k = 0; k < upper.diagonal.size(); ++k)
    {
        const Index step = to_index(k);
        const std::span<const Link> links = upper.rows.at<Link>(step);
        for (std::size_t q = 0; q < links.size(); ++q)
        {
            const std::span<const Link> column = upper.columns.at<Link>(links[q].index);
            const bool inside = links[q].slot >= 0 && to_size(links[q].slot) < column.size();
            if (!inside || column[to_size(links[q].slot)].index != step ||
                to_size(column[to_size(links[q].slot)].slot) != q)
            {
                return false;
            }
        }
    }
    return true;
}

Offset row_entries(const Upper &upper)
{
    Offset entries = 0;
    for (std::size_t k = 0; k < upper.diagonal.size(); ++k)
    {
        entries += upper.rows.length(to_index(k));
    }
    return entries;
}

Offset column_entries(const Upper &upper)
{
    Offset entries = 0;
    for (std::size_t p = 0; p < upper.steps.size(); ++p)
    {
        entries += upper.columns.length(to_index(p));
    }
    return entries;
}

}

bool same(const linalg::lu::Factors &a, const linalg::lu::Factors &b)
{
    const bool shape = a.rows == b.rows && a.positions == b.positions;
    const bool scales = same(a.pivots, b.pivots) && same(a.norms, b.norms);
    return shape && scales && same_triangle(a.lower, b.lower) && same_triangle(a.upper, b.upper);
}

bool same(const linalg::lu::Updates &a, const linalg::lu::Updates &b)
{
    const bool scales = same(a.gains, b.gains) && same(a.norms, b.norms);
    return a.room == b.room && scales && same_etas(a.etas, b.etas) && same_upper(a.upper, b.upper);
}

bool linked(const linalg::lu::Upper &upper)
{
    const Offset entries = upper.entries;
    return linked_rows(upper) && row_entries(upper) == entries && column_entries(upper) == entries;
}

}
