#include "presolve/parallel.hpp"

#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/numeric/zero.hpp"
#include "presolve/matrix.hpp"

#include <algorithm>
#include <cmath>
#include <compare>
#include <cstddef>
#include <span>
#include <vector>

namespace biyos::presolve
{

namespace
{

struct Term
{
    Index index;
    Real coefficient;
    Real ratio;
};

struct Normal
{
    Index row;
    std::span<const Term> terms;
};

bool mergeable(const Row &row) noexcept
{
    return row.kept && row.affine && row.live > 0;
}

Real first_live(const Matrix &matrix, Index row) noexcept
{
    for (const Entry &entry : matrix.row_entries(row))
    {
        if (!matrix.column(entry.index).booked)
        {
            return entry.coefficient;
        }
    }
    return 0.0;
}

void add_terms(const Matrix &matrix, Index row, std::vector<Term> &terms)
{
    const Real head = first_live(matrix, row);
    for (const Entry &entry : matrix.row_entries(row))
    {
        if (!matrix.column(entry.index).booked)
        {
            terms.push_back({.index = entry.index,
                             .coefficient = entry.coefficient,
                             .ratio = entry.coefficient / head});
        }
    }
}

std::vector<Term> terms_of(const Matrix &matrix, std::span<const Index> rows)
{
    std::vector<Term> terms;
    for (const Index i : rows)
    {
        if (mergeable(matrix.row(i)))
        {
            add_terms(matrix, i, terms);
        }
    }
    return terms;
}

std::vector<Normal> normals_of(const Matrix &matrix,
                               std::span<const Index> rows,
                               std::span<const Term> terms)
{
    std::vector<Normal> normals;
    std::size_t first = 0;
    for (const Index i : rows)
    {
        const Row &row = matrix.row(i);
        if (mergeable(row))
        {
            const std::size_t size = to_size(row.live);
            normals.push_back({.row = i, .terms = terms.subspan(first, size)});
            first += size;
        }
    }
    return normals;
}

std::strong_ordering order_of(const Normal &a, const Normal &b) noexcept
{
    if (const auto size = a.terms.size() <=> b.terms.size(); size != 0)
    {
        return size;
    }
    for (std::size_t k = 0; k < a.terms.size(); ++k)
    {
        if (const auto index = a.terms[k].index <=> b.terms[k].index; index != 0)
        {
            return index;
        }
    }
    for (std::size_t k = 0; k < a.terms.size(); ++k)
    {
        if (const auto ratio = std::strong_order(a.terms[k].ratio, b.terms[k].ratio); ratio != 0)
        {
            return ratio;
        }
    }
    return a.row <=> b.row;
}

bool before(const Normal &a, const Normal &b) noexcept
{
    return order_of(a, b) < 0;
}

bool parallel(const Normal &a, const Normal &b) noexcept
{
    if (a.terms.size() != b.terms.size())
    {
        return false;
    }
    for (std::size_t k = 0; k < a.terms.size(); ++k)
    {
        const Term &first = a.terms[k];
        const Term &second = b.terms[k];
        if (first.index != second.index || !Tolerances::same_ratio(second.ratio, first.ratio))
        {
            return false;
        }
    }
    return true;
}

bool smaller(const Normal &a, const Normal &b) noexcept
{
    return std::abs(a.terms[0].coefficient) < std::abs(b.terms[0].coefficient);
}

Real remainder_of(const Normal &into, const Normal &row, std::size_t k) noexcept
{
    const Real kept = into.terms[0].coefficient;
    const Real dropped = row.terms[0].coefficient;
    const Real coefficient = into.terms[k].coefficient;
    const Real product = dropped * coefficient;
    const Real error = std::fma(-dropped, coefficient, product);
    const Real difference = std::fma(row.terms[k].coefficient, kept, -product) + error;
    return std::abs(difference / kept);
}

Real largest(const Bounds &bounds, const Tolerances &tolerances) noexcept
{
    const auto [lower, upper] = tolerances.accepted(bounds.lower, bounds.upper, bounds.band);
    return (std::max)(std::abs(lower), std::abs(upper));
}

Real mismatch_of(const Matrix &matrix,
                 const Normal &into,
                 const Normal &row,
                 const Tolerances &tolerances) noexcept
{
    Real mismatch = 0.0;
    for (std::size_t k = 0; k < into.terms.size(); ++k)
    {
        const Real remainder = remainder_of(into, row, k);
        if (!is_zero(remainder))
        {
            const Bounds &bounds = matrix.column(into.terms[k].index).bounds;
            mismatch += remainder * largest(bounds, tolerances);
        }
    }
    return mismatch;
}

void add_merges(const Matrix &matrix,
                std::span<const Normal> run,
                const Tolerances &tolerances,
                std::vector<Merge> &merges)
{
    const Normal &stayer = *std::ranges::max_element(run, smaller);
    const Real kept = stayer.terms[0].coefficient;
    for (const Normal &member : run)
    {
        if (member.row != stayer.row && parallel(stayer, member))
        {
            const Real mismatch = mismatch_of(matrix, stayer, member, tolerances);
            merges.push_back({.into = stayer.row,
                              .row = member.row,
                              .ratio = member.terms[0].coefficient / kept,
                              .mismatch = mismatch});
        }
    }
}

}

std::vector<Merge> merges_of(const Matrix &matrix,
                             std::span<const Index> rows,
                             const Tolerances &tolerances)
{
    const std::vector<Term> terms = terms_of(matrix, rows);
    std::vector<Normal> normals = normals_of(matrix, rows, terms);
    std::ranges::sort(normals, before);
    std::vector<Merge> merges;
    for (std::size_t first = 0; first < normals.size();)
    {
        std::size_t last = first + 1;
        while (last < normals.size() && parallel(normals[first], normals[last]))
        {
            ++last;
        }
        add_merges(matrix, std::span(normals).subspan(first, last - first), tolerances, merges);
        first = last;
    }
    return merges;
}

}
