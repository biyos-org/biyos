#pragma once

#include "core/events/stream.hpp"
#include "core/numbers.hpp"
#include "core/timing/timer.hpp"
#include "linalg/dense/tile.hpp"
#include "linalg/factor/factor.hpp"
#include "linalg/kernel/kernel.hpp"
#include "linalg/numeric/solve/sweep.hpp"
#include "linalg/numeric/solve/work.hpp"

#include <span>

namespace biyos::linalg::numeric
{

class Substitution
{
  public:
    Substitution(const Factors &factors, Kernel &kernel, std::span<const Real> scale, Work &work);

    void fit(Index width, Stream stream);
    void run(Part part, Tile<Real> block, const Timing &timing);

  private:
    void lower(Tile<Real> block, const Timing &timing);
    void upper(Tile<Real> block, const Timing &timing);

    Factors factors_;
    std::span<const Real> scale_;
    Work &work_;
    Sweep sweep_;
};

}
