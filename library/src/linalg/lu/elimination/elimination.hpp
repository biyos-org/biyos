#pragma once

#include "core/numbers.hpp"
#include "linalg/lu/elimination/active.hpp"
#include "linalg/lu/elimination/buckets.hpp"
#include "linalg/lu/factors.hpp"

#include <compare>
#include <vector>

namespace biyos::linalg::lu
{

enum class Room
{
    Enough,
    Short,
};

struct Capacities
{
    Offset columns = 0;
    Offset rows = 0;
    Offset lower = 0;
    Offset upper = 0;
};

struct Singleton
{
    Index row;
    Index position;

    auto operator<=>(const Singleton &) const = default;
};

struct Elimination
{
    Active active;
    Lists lists;
    Factors factors;
    std::vector<Index> marks;
    std::vector<Index> tails;
    std::vector<Index> counts;
    std::vector<Singleton> queue;
    Offset entries = 0;
    Offset scans = 0;
};

void widen(Capacities &capacities, Offset entries, Index size) noexcept;
void grow(Capacities &capacities, Index size) noexcept;
void reset(Elimination &elimination, Index size, const Capacities &capacities);
Index steps_of(const Elimination &elimination) noexcept;
Room pivot(Elimination &elimination, Index row, Index position);
void pivot_logical(Elimination &elimination, Index row, Index position, Real value);
void reject(Elimination &elimination, Index position);
void complete(Elimination &elimination, const Deficiency &deficiency, Real value);

}
