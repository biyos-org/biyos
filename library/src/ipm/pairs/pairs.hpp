#pragma once

#include "core/bricks/brick.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/options/options.hpp"
#include "core/timing/timer.hpp"
#include "ipm/form/pair.hpp"
#include "ipm/form/problem.hpp"

#include <span>
#include <string_view>

namespace biyos::ipm
{

class Pairing : public Brick
{
  public:
    static constexpr std::string_view kRole = "pairs";
    static constexpr Option kOption = Option::IpmPairs;

    Problem &prepare(Problem &inner,
                     std::span<const Pair> pairs,
                     const Tolerances &tolerances,
                     Timing timing);

  private:
    virtual Problem &do_prepare(Problem &inner,
                                std::span<const Pair> pairs,
                                const Tolerances &tolerances,
                                Timing timing) = 0;
};

}
