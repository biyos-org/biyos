#pragma once

#include "core/numbers.hpp"
#include "linalg/sparse/permutation.hpp"

#include <span>
#include <vector>

namespace biyos::linalg::symbolic
{

constexpr Index kRoot = -1;

class Children
{
  public:
    explicit Children(std::span<const Index> parent);

    Index size() const noexcept;
    std::span<const Index> of(Index node) const noexcept;
    std::span<Index> of(Index node) noexcept;
    std::span<const Index> roots() const noexcept;

  private:
    std::vector<Offset> starts_;
    std::vector<Index> items_;
};

std::vector<Index> postorder(const Children &children);
std::vector<Index> relabelled(std::span<const Index> parent, const Permutation &order);

}
