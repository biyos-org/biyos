#pragma once

#include "core/numbers.hpp"
#include "linalg/dense/diagonal.hpp"
#include "linalg/dense/tile.hpp"
#include "linalg/front/refusals.hpp"
#include "linalg/front/turns.hpp"
#include "linalg/front/window.hpp"
#include "linalg/kernel/kernel.hpp"
#include "linalg/pivot/pivot.hpp"

#include <memory>
#include <vector>

namespace biyos::linalg
{

class Threshold final : public Pivoting
{
  public:
    Capabilities capabilities() const noexcept override;
    void prepare(Index largest) override;
    std::unique_ptr<Pivoting> fresh() const override;

  private:
    Elimination do_eliminate(Kernel &kernel,
                             Front front,
                             Signs signs,
                             const Settings &settings) override;

    void start(const Front &front, Real small);
    void zero_at(Index k, Index pivots);
    Diagonal pivot_at(Tile<Real> a, Index k, Index size, Index pivots);
    Elimination result(Index summed, Index count, Index pivots, const Counts &counts) const;

    std::vector<Real> floors_;
    std::vector<Real> main_;
    std::vector<Real> below_;
    std::vector<Index> sizes_;
    Window::Room room_;
    Turns turns_;
    Refusals refusals_;
};

}
