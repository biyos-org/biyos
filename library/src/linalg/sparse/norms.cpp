#include "linalg/sparse/norms.hpp"

#include "core/env/pool.hpp"
#include "core/numbers.hpp"
#include "linalg/sparse/pattern.hpp"
#include "linalg/sparse/ranges.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <span>
#include <vector>

namespace biyos::linalg
{

namespace
{

constexpr std::size_t kShares = 8;

template <Pairing Order> Real size_of(Real left, Real value, Real right) noexcept
{
    if constexpr (Order == Pairing::Paired)
    {
        return std::abs(left * right * value);
    }
    else
    {
        return left * std::abs(value) * right;
    }
}

struct Scaled
{
    const Pattern &pattern;
    std::span<const Real> values;
    std::span<const Real> scale;
    Pairing pairing;

    void raise(Range columns, std::span<Real> largest) const noexcept;
    template <Pairing Order> void gather(Range columns, std::span<Real> largest) const noexcept;
};

void Scaled::raise(Range columns, std::span<Real> largest) const noexcept
{
    switch (pairing)
    {
    case Pairing::Chained:
        gather<Pairing::Chained>(columns, largest);
        return;
    case Pairing::Paired:
        gather<Pairing::Paired>(columns, largest);
        return;
    }
}

template <Pairing Order> void Scaled::gather(Range columns, std::span<Real> largest) const noexcept
{
    const std::size_t first = to_size(columns.first);
    const std::size_t last = to_size(columns.last);
    const std::span<const Offset> starts = pattern.starts();
    const std::span<const Index> rows = pattern.rows();
    std::size_t k = to_size(starts[first]);
    for (std::size_t j = first; j < last; ++j)
    {
        const std::size_t end = to_size(starts[j + 1]);
        Real most = largest[j];
        for (; k < end; ++k)
        {
            const std::size_t i = to_size(rows[k]);
            const Real size = size_of<Order>(scale[i], values[k], scale[j]);
            largest[i] = (std::max)(largest[i], size);
            most = (std::max)(most, size);
        }
        largest[j] = most;
    }
}

void drain(std::span<Real> own, std::span<Real> largest) noexcept
{
    for (std::size_t i = 0; i < own.size(); ++i)
    {
        largest[i] = (std::max)(largest[i], own[i]);
        own[i] = 0.0;
    }
}

struct Sweep
{
    const Scaled &scaled;
    std::span<std::vector<Real>> lanes;
    std::size_t parts;

    void operator()(std::size_t part, std::size_t lane) const noexcept
    {
        scaled.raise(range_of(scaled.pattern.starts(), part, parts), lanes[lane]);
    }
};

struct Merge
{
    std::span<std::vector<Real>> lanes;
    std::span<Real> largest;

    void operator()(std::size_t part, std::size_t) const noexcept
    {
        const std::size_t first = largest.size() * part / lanes.size();
        const std::size_t last = largest.size() * (part + 1) / lanes.size();
        const std::span<Real> rows = largest.subspan(first, last - first);
        std::ranges::fill(rows, 0.0);
        for (std::vector<Real> &own : lanes)
        {
            drain(std::span(own).subspan(first, rows.size()), rows);
        }
    }
};

}

void column_largest(const Pattern &pattern,
                    std::span<const Real> values,
                    std::span<const Real> scale,
                    Pairing pairing,
                    std::span<Real> largest) noexcept
{
    const Scaled scaled{.pattern = pattern, .values = values, .scale = scale, .pairing = pairing};
    std::ranges::fill(largest, 0.0);
    scaled.raise({.first = 0, .last = pattern.size()}, largest);
}

Norms::Norms(Pool &pool, std::size_t threads) noexcept : pool_(pool), threads_(threads) {}

void Norms::prepare(Index size, Offset entries)
{
    const std::size_t lanes = (std::min)(threads_, most_lanes(size, entries));
    lanes_.assign(lanes > 1 ? lanes : 0, std::vector<Real>(to_size(size), 0.0));
}

void Norms::measure(const Pattern &pattern,
                    std::span<const Real> values,
                    std::span<const Real> scale,
                    Pairing pairing,
                    std::span<Real> largest) noexcept
{
    if (lanes_.empty())
    {
        column_largest(pattern, values, scale, pairing, largest);
        return;
    }
    const Scaled scaled{.pattern = pattern, .values = values, .scale = scale, .pairing = pairing};
    Sweep sweep{.scaled = scaled, .lanes = lanes_, .parts = kShares * lanes_.size()};
    pool_.run(lanes_.size(), sweep.parts, sweep);
    Merge merge{.lanes = lanes_, .largest = largest};
    pool_.run(lanes_.size(), lanes_.size(), merge);
}

}
