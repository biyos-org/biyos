#pragma once

#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/timing/timer.hpp"
#include "linalg/lu/elimination/elimination.hpp"
#include "linalg/lu/factors.hpp"
#include "linalg/lu/solve.hpp"
#include "linalg/lu/source.hpp"

#include <span>
#include <vector>

namespace biyos::linalg
{

class Lu
{
  public:
    explicit Lu(const Tolerances &tolerances);

    const Deficiency &factor(const Source &source,
                             std::span<const Index> chosen,
                             Real u,
                             Timing timing);
    Deficiency complete();
    void solve(std::span<Real> x);
    void solve_transposed(std::span<Real> x);
    const lu::Factors &factors() const;
    Index growths() const noexcept;
    Offset scans() const noexcept;

  private:
    void check_factor() const;
    void check_size(std::span<const Real> x) const;

    Tolerances tolerances_;
    lu::Elimination elimination_;
    lu::Capacities capacities_;
    lu::Scratch scratch_;
    Deficiency deficiency_;
    std::vector<Index> marks_;
    Real logical_ = 0.0;
    Index size_ = lu::kNone;
    Index growths_ = 0;
};

}
