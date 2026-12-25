#pragma once

#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "simplex/basis/basis.hpp"
#include "simplex/basis/factor.hpp"
#include "simplex/form/column.hpp"
#include "simplex/form/form.hpp"
#include "simplex/run.hpp"

#include <cstdint>
#include <span>
#include <vector>

namespace biyos::simplex
{

class Enclosure
{
  public:
    explicit Enclosure(const Form &form);

    void weigh(const Basis &basis, const Bounds &bounds, std::span<const Real> y, Index leaving);
    void place(const Basis &basis, std::span<const Real> x);
    void pin();
    Next close(Run &run);

    bool known() const noexcept;
    std::span<const Noisy> entries() const noexcept;

  private:
    using Unit = Next (Enclosure::*)(Run &run, Index source);

    void clear() noexcept;
    Next transposed(Run &run, Index source);
    Next forward(Run &run, Index source);
    Real spread();
    void enqueue(std::size_t unit);
    void gather(Real weight, Real total) noexcept;
    void finish() noexcept;

    const Form &form_;
    Unit unit_ = nullptr;
    std::vector<Noisy> entries_;
    std::vector<Index> variables_;
    std::vector<std::uint8_t> pinned_;
    std::vector<std::uint8_t> queued_;
    std::vector<Index> queue_;
    std::vector<Real> residual_;
    std::vector<Real> solution_;
    std::vector<Real> point_;
    std::vector<Real> gains_;
    std::vector<Real> largest_;
    std::vector<Sum> sums_;
    Sum carry_;
    Real radius_ = 0.0;
    bool known_ = false;
};

}
