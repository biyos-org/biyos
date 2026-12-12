#pragma once

#include "core/bricks/brick.hpp"
#include "core/numbers.hpp"
#include "core/options/options.hpp"
#include "core/timing/timer.hpp"
#include "linalg/sparse/pattern.hpp"
#include "linalg/sparse/permutation.hpp"

#include <cstdint>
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

    struct Hints
    {
        std::span<const std::int8_t> signs{};
        std::span<const Index> pairs{};
    };

    virtual Capabilities capabilities() const noexcept = 0;
    virtual void prepare(Index size, Offset entries) = 0;

    Permutation order(const Pattern &graph, const Hints &hints, Timing timing);

  private:
    virtual void fill(const Pattern &graph, const Hints &hints, std::span<Index> order) = 0;
};

}
