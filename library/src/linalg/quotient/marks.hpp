#pragma once

#include "core/numbers.hpp"

#include <vector>

namespace biyos::linalg::quotient
{

class Marks
{
  public:
    void prepare(Index size);
    void renew() noexcept;
    void set(Index node) noexcept;
    bool has(Index node) const noexcept;

  private:
    Offset current_ = 1;
    std::vector<Offset> stamps_;
};

}
