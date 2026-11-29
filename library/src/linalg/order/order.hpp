#pragma once

#include "core/bricks/brick.hpp"
#include "core/numbers.hpp"
#include "core/options/options.hpp"
#include "core/timing/timer.hpp"
#include "linalg/sparse/pattern.hpp"
#include "linalg/sparse/permutation.hpp"

#include <span>
#include <string_view>

namespace biyos::linalg
{

class Ordering : public Brick
{
  public:
    static constexpr std::string_view kRole = "order";
    static constexpr Option kOption = Option::LinalgOrder;

    struct Capabilities
    {
        bool adjacent;
        bool locked;
    };

    virtual Capabilities capabilities() const noexcept = 0;
    virtual void prepare(Index size, Offset entries) = 0;

    Permutation order(const Pattern &graph, std::span<const Index> pairs, Timing timing);

  private:
    virtual void fill(const Pattern &graph, std::span<Index> order) = 0;
};

}
