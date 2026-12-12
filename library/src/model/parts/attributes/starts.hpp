#pragma once

#include "core/numbers.hpp"

#include <limits>
#include <span>
#include <string_view>
#include <vector>

namespace biyos
{

inline constexpr Real kNoStart = std::numeric_limits<Real>::quiet_NaN();

class RecordStarts
{
  public:
    Real at(Index index) const noexcept;
    void set(std::string_view noun,
             std::string_view what,
             Index size,
             std::span<const Index> indices,
             std::span<const Real> values);
    void remove(std::string_view noun, Index size, std::span<const Index> indices);
    void renumber(std::span<const Index> map) noexcept;

  private:
    std::vector<Real> values_;
};

}
