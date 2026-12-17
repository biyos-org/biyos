#pragma once

#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"

#include <span>
#include <string_view>
#include <vector>

namespace biyos
{

struct Tolerance
{
    Real absolute;
    Real relative;
};

Band band_of(Tolerance tolerance) noexcept;

class RecordTolerances
{
  public:
    Tolerance at(Index index) const noexcept;
    void set(std::string_view noun,
             Index size,
             std::span<const Index> indices,
             std::span<const Real> absolute,
             std::span<const Real> relative);
    void remove(std::string_view noun, Index size, std::span<const Index> indices);
    void renumber(std::span<const Index> map) noexcept;

  private:
    std::vector<Index> indices_;
    std::vector<Tolerance> values_;
};

}
