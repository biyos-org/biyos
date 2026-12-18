#pragma once

#include "core/numbers.hpp"
#include "linalg/numeric/split.hpp"
#include "linalg/symbolic/analyse.hpp"

#include <span>
#include <vector>

namespace biyos::linalg::numeric
{

struct Room
{
    Offset values;
    Offset rows;
    Offset stack;
    Offset held;
    Index front;
};

struct Footprint
{
    Offset peak;
    Offset held;
};

bool fits(const Room &need, const Room &room) noexcept;

class Budget
{
  public:
    Budget() = default;
    Budget(const symbolic::Tree &tree, std::span<const Index> nodes, const Footprint &footprint);

    Room room() const noexcept;
    void grow(const Room &need, Index step) noexcept;

  private:
    Room base_{};
    Room room_{};
    Room cap_{};
    std::vector<Offset> values_;
    std::vector<Offset> rows_;
};

std::vector<Budget> budgets_of(const symbolic::Tree &tree, const Split &split);

}
