#pragma once

#include "core/numbers.hpp"
#include "linalg/order/order.hpp"
#include "linalg/sparse/pattern.hpp"

#include <span>

namespace biyos::linalg
{

class Natural final : public Ordering
{
  public:
    Capabilities capabilities() const noexcept override;
    void prepare(Index size, Offset entries) override;

  private:
    void fill(const Pattern &graph, const Hints &hints, std::span<Index> order) override;
};

}
