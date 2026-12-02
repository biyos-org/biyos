#pragma once

#include "core/numbers.hpp"
#include "linalg/symbolic/analyse.hpp"

#include <vector>

namespace biyos::linalg::numeric
{

struct Room
{
    Offset values;
    Offset rows;
    Offset stack;
    Index front;
};

bool fits(const Room &need, const Room &room) noexcept;

class Budget
{
  public:
    Budget() = default;
    explicit Budget(const symbolic::Tree &tree);

    Room room() const noexcept;
    void grow(const Room &need, Index node) noexcept;

  private:
    Room base_{};
    Room room_{};
    Room cap_{};
    std::vector<Offset> values_;
    std::vector<Offset> rows_;
};

}
