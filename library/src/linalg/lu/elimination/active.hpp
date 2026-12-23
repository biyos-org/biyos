#pragma once

#include "core/numbers.hpp"
#include "linalg/lu/elimination/segments.hpp"

#include <cstdint>
#include <vector>

namespace biyos::linalg::lu
{

constexpr Index kNone = -1;

struct Link
{
    Index index;
    Index slot;
};

struct Scale
{
    Real largest;
    Real floor;
    Index above;
    bool stale;
};

enum class State : std::uint8_t
{
    Active,
    Pivoted,
    Rejected,
};

struct States
{
    std::vector<State> positions;
    std::vector<State> rows;
};

struct Active
{
    void reset(Index size, Offset entries, Offset pattern);
    Index size() const noexcept { return to_index(scales.size()); }
    Index offset_of(Index position, Index row) const noexcept;
    Real value_at(Index position, Index slot) const noexcept;
    bool above_floor(Index position, Real value) const noexcept;
    bool viable(Index position) const noexcept;
    Real largest(Index position) noexcept;
    void measure(Index position) noexcept;
    Real take(Index position, Index slot) noexcept;
    void unlink(Index row, Index slot) noexcept;

    Segments<Link, Real> columns;
    Segments<Link> rows;
    std::vector<Scale> scales;
    States states;
};

}
