#pragma once

#include "core/numbers.hpp"
#include "linalg/dense/diagonal.hpp"
#include "linalg/kernel/kernel.hpp"
#include "linalg/pivot/pivot.hpp"

#include <memory>
#include <vector>

namespace biyos::linalg
{

class Quasidefinite final : public Pivoting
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

    Diagonal pivot_at(Index k, Real pivot);
    Elimination result(Index summed, Index count, const Counts &counts) const;

    std::vector<Index> permutation_;
    std::vector<Real> main_;
    std::vector<Real> below_;
    std::vector<Index> sizes_;
    std::vector<Real> panel_;
};

}
