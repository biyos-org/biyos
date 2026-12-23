#pragma once

#include "core/numeric/tolerances.hpp"
#include "core/timing/timer.hpp"
#include "ipm/form/pair.hpp"
#include "ipm/form/problem.hpp"
#include "ipm/pairs/pairs.hpp"

#include <memory>
#include <span>

namespace biyos::ipm
{

class Penalized;

class Penalty final : public Pairing
{
  public:
    Penalty();
    ~Penalty() override;

  private:
    Problem &do_prepare(Problem &inner,
                        std::span<const Pair> pairs,
                        const Tolerances &tolerances,
                        Timing timing) override;

    std::unique_ptr<Penalized> problem_;
};

}
