#include "systems.hpp"

#include "core/numbers.hpp"
#include "draws.hpp"
#include "entries.hpp"
#include "linalg/sparse/block.hpp"
#include "linalg/sparse/matrix.hpp"
#include "linalg/sparse/pattern.hpp"
#include "linalg/sparse/permutation.hpp"

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <span>
#include <stdexcept>
#include <utility>
#include <vector>

namespace biyos::test
{

namespace
{

using linalg::Block;
using linalg::Matrix;
using linalg::Pattern;
using linalg::Permutation;

constexpr Real kMargin = 1.0;
constexpr Real kWeak = 1e-12;
constexpr Index kStrong = 10;
constexpr std::array kFactors{-2.0, -1.0, 1.0, 2.0};

struct Range
{
    Index first;
    Index count;
};

struct Term
{
    Index column;
    Real value;
};

using Row = std::vector<Term>;

void check(const Sizes &sizes, Index copies)
{
    const bool negative = sizes.primal < 0 || sizes.dual < 0 || sizes.links < 0 || copies < 0;
    const bool sourced = copies == 0 || copies < sizes.dual;
    if (negative || !sourced || sizes.dual - copies > sizes.primal)
    {
        throw std::invalid_argument("sizes out of range");
    }
}

void add_dominant(std::vector<Entry> &entries, Engine &engine, Range range, Index links, Real sign)
{
    std::vector<Real> sums(to_size(range.count), 0.0);
    for (Index j = 0; j + 1 < range.count; ++j)
    {
        for (Index link = 0; link < links; ++link)
        {
            const Index i = j + 1 + below(engine, range.count - j - 1);
            const Real value = dyadic(engine);
            entries.push_back({.row = range.first + i, .column = range.first + j, .value = value});
            sums[to_size(i)] += std::abs(value);
            sums[to_size(j)] += std::abs(value);
        }
    }
    for (Index j = 0; j < range.count; ++j)
    {
        const Index at = range.first + j;
        entries.push_back({.row = at, .column = at, .value = sign * (sums[to_size(j)] + kMargin)});
    }
}

std::vector<Row> coupling(Engine &engine, const Sizes &sizes, Index independent)
{
    const std::vector<Index> columns = shuffled(engine, sizes.primal);
    const Index spare = sizes.primal - independent;
    const Index links = spare > 0 ? sizes.links : 0;
    std::vector<Row> rows(to_size(independent));
    for (Index i = 0; i < independent; ++i)
    {
        Row &row = rows[to_size(i)];
        row.push_back({.column = columns[to_size(i)], .value = pivot(engine)});
        for (Index link = 0; link < links; ++link)
        {
            const Index column = columns[to_size(independent + below(engine, spare))];
            row.push_back({.column = column, .value = dyadic(engine)});
        }
    }
    return rows;
}

void add_copies(std::vector<Row> &rows, Engine &engine, Index copies)
{
    const auto sources = to_index(rows.size());
    for (Index copy = 0; copy < copies; ++copy)
    {
        Row row = rows[to_size(below(engine, sources))];
        const Real factor = kFactors[to_size(below(engine, to_index(kFactors.size())))];
        for (Term &term : row)
        {
            term.value *= factor;
        }
        rows.push_back(std::move(row));
    }
}

void add_rows(std::vector<Entry> &entries, Index first, std::span<const Row> rows)
{
    for (std::size_t i = 0; i < rows.size(); ++i)
    {
        const Index at = first + to_index(i);
        for (const Term &term : rows[i])
        {
            entries.push_back({.row = at, .column = term.column, .value = term.value});
        }
    }
}

void add_weak(std::vector<Entry> &entries, Engine &engine, Range range)
{
    for (Index at = range.first; at < range.first + range.count; ++at)
    {
        const Real scale = below(engine, kStrong) == 0 ? 1.0 : kWeak;
        const Real value = scale * std::abs(dyadic(engine));
        entries.push_back({.row = at, .column = at, .value = value});
    }
}

void add_zeros(std::vector<Entry> &entries, Range range)
{
    for (Index at = range.first; at < range.first + range.count; ++at)
    {
        entries.push_back({.row = at, .column = at, .value = 0.0});
    }
}

System finish(Engine &engine, Index n, std::vector<Entry> entries, Inertia inertia)
{
    relabel(entries, Permutation(shuffled(engine, n)));
    Matrix matrix = assemble(n, std::move(entries));
    Block dense = dense_of(matrix);
    return {.matrix = std::move(matrix), .dense = std::move(dense), .inertia = inertia};
}

System saddle(std::uint64_t seed, const Sizes &sizes, Index copies)
{
    check(sizes, copies);
    Engine engine(seed);
    std::vector<Entry> entries;
    add_dominant(entries, engine, {.first = 0, .count = sizes.primal}, sizes.links, 1.0);
    add_zeros(entries, {.first = sizes.primal, .count = sizes.dual});
    std::vector<Row> rows = coupling(engine, sizes, sizes.dual - copies);
    add_copies(rows, engine, copies);
    add_rows(entries, sizes.primal, rows);
    const Inertia inertia{
        .positive = sizes.primal,
        .negative = sizes.dual - copies,
        .zero = copies,
    };
    return finish(engine, sizes.primal + sizes.dual, std::move(entries), inertia);
}

Index exponent(Index place, Index n, int spread)
{
    return n > 1 ? -spread + 2 * spread * place / (n - 1) : 0;
}

}

System quasidefinite(std::uint64_t seed, const Sizes &sizes)
{
    check(sizes, 0);
    Engine engine(seed);
    std::vector<Entry> entries;
    add_dominant(entries, engine, {.first = 0, .count = sizes.primal}, sizes.links, 1.0);
    add_dominant(entries, engine, {.first = sizes.primal, .count = sizes.dual}, sizes.links, -1.0);
    add_rows(entries, sizes.primal, coupling(engine, sizes, sizes.dual));
    const Inertia inertia{.positive = sizes.primal, .negative = sizes.dual, .zero = 0};
    return finish(engine, sizes.primal + sizes.dual, std::move(entries), inertia);
}

System indefinite(std::uint64_t seed, const Sizes &sizes)
{
    return saddle(seed, sizes, 0);
}

System singular(std::uint64_t seed, const Sizes &sizes, Index copies)
{
    return saddle(seed, sizes, copies);
}

System weak(std::uint64_t seed, const Sizes &sizes)
{
    check(sizes, 0);
    Engine engine(seed);
    std::vector<Entry> entries;
    add_weak(entries, engine, {.first = 0, .count = sizes.primal});
    add_zeros(entries, {.first = sizes.primal, .count = sizes.dual});
    add_rows(entries, sizes.primal, coupling(engine, sizes, sizes.dual));
    const Inertia inertia{.positive = sizes.primal, .negative = sizes.dual, .zero = 0};
    return finish(engine, sizes.primal + sizes.dual, std::move(entries), inertia);
}

System badly_scaled(const System &system, std::uint64_t seed, int spread)
{
    Engine engine(seed);
    const Pattern &pattern = system.matrix.pattern();
    const Index n = pattern.size();
    const std::vector<Index> places = shuffled(engine, n);
    std::vector<Real> values(system.matrix.values().begin(), system.matrix.values().end());
    for (Index j = 0; j < n; ++j)
    {
        const auto begin = to_size(pattern.starts()[to_size(j)]);
        const auto end = to_size(pattern.starts()[to_size(j) + 1]);
        const Index column = exponent(places[to_size(j)], n, spread);
        for (auto k = begin; k < end; ++k)
        {
            const Index row = exponent(places[to_size(pattern.rows()[k])], n, spread);
            values[k] = std::ldexp(values[k], row + column);
        }
    }
    Matrix matrix(pattern, std::move(values));
    Block dense = dense_of(matrix);
    return {.matrix = std::move(matrix), .dense = std::move(dense), .inertia = system.inertia};
}

System dependent()
{
    Matrix matrix = assemble(5,
                             {{0, 0, 8.0},
                              {3, 0, 3.0},
                              {4, 0, 4.0},
                              {1, 1, 4.0},
                              {2, 2, 4.0},
                              {3, 3, 0.0},
                              {4, 4, 0.0}});
    Block dense = dense_of(matrix);
    const Inertia inertia{.positive = 3, .negative = 1, .zero = 1};
    return {.matrix = std::move(matrix), .dense = std::move(dense), .inertia = inertia};
}

}
