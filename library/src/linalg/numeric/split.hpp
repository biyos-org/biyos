#pragma once

#include "core/numbers.hpp"
#include "linalg/symbolic/assembly.hpp"

#include <span>
#include <vector>

namespace biyos::linalg::numeric
{

constexpr Offset kGrain = Offset{1} << 22;

class Split
{
  public:
    Split() = default;
    Split(std::span<const symbolic::Node> nodes, std::span<const Offset> flops, Offset grain);

    Index tasks() const noexcept;
    Index top() const noexcept;
    Index owner(Index node) const noexcept;
    std::span<const Index> shelf(Index shelf) const noexcept;

  private:
    std::vector<Index> nodes_;
    std::vector<Index> starts_{0, 0};
    std::vector<Index> owners_;
};

}
