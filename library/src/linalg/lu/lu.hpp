#pragma once

#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/timing/timer.hpp"
#include "linalg/lu/elimination/elimination.hpp"
#include "linalg/lu/factors.hpp"
#include "linalg/lu/marks.hpp"
#include "linalg/lu/solve.hpp"
#include "linalg/lu/source.hpp"
#include "linalg/lu/update.hpp"

#include <span>
#include <vector>

namespace biyos::linalg
{

class Lu
{
  public:
    Lu(const Tolerances &tolerances, Real store);

    const Deficiency &factor(const Source &source,
                             std::span<const Index> chosen,
                             Real u,
                             Timing timing);
    Deficiency complete();
    lu::Update replace(Index position, lu::Column column, Real pivot);
    void solve(std::span<Real> x);
    void solve_transposed(std::span<Real> x);
    const lu::Factors &factors() const;
    const lu::Updates &updates() const;
    lu::Counts counts() const;
    Index growths() const noexcept;
    Offset scans() const noexcept;

  private:
    lu::Product product() const noexcept;
    void load(Index size);
    void touch() noexcept;
    void check_factor() const;
    void check_complete() const;
    void check_size(std::span<const Real> x) const;

    Tolerances tolerances_;
    lu::Elimination elimination_;
    lu::Capacities capacities_;
    lu::Scratch scratch_;
    Deficiency deficiency_;
    lu::Marks marks_;
    lu::Updates updates_;
    lu::Spare spare_;
    Real store_;
    Offset built_ = 0;
    Offset touched_ = 0;
    Real logical_ = 0.0;
    Index size_ = lu::kNone;
    Index growths_ = 0;
};

}
