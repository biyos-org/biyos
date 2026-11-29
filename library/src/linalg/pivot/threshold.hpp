#pragma once

#include "core/numbers.hpp"
#include "linalg/dense/tile.hpp"
#include "linalg/kernel/kernel.hpp"
#include "linalg/pivot/pivot.hpp"

#include <vector>

namespace biyos::linalg
{

class Threshold final : public Pivoting
{
  public:
    Capabilities capabilities() const noexcept override;
    void prepare(Index largest) override;

  private:
    Elimination do_eliminate(Kernel &kernel,
                             Front front,
                             Signs signs,
                             const Settings &settings) override;

    void zero_at(Tile<Real> a, Index k, Index pivots);
    Diagonal pivot_at(Tile<Real> a, Index k, Index size, Index pivots);
    void update(Kernel &kernel, Tile<Real> a, Index k, const Diagonal &d);
    Elimination result(Index summed, Index count, Index pivots, const Counts &counts) const;

    std::vector<Index> permutation_;
    std::vector<Real> main_;
    std::vector<Real> below_;
    std::vector<Index> sizes_;
    std::vector<Real> panel_;
};

}
