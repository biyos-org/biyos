#pragma once

#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/timing/timer.hpp"
#include "linalg/lu/factors.hpp"
#include "linalg/lu/lu.hpp"
#include "simplex/basis/basis.hpp"
#include "simplex/form/form.hpp"

#include <span>

namespace biyos::simplex
{

enum class Next
{
    Continue,
    Refactor,
    Repeat,
    Reject,
};

struct Tally
{
    Index refactors = 0;
    Offset nonzeros = 0;
};

class Factor
{
  public:
    Factor(const Matrix &columns, const Tolerances &tolerances, Real u);
    Factor(const Matrix &&columns, const Tolerances &tolerances, Real u) = delete;

    [[nodiscard]] linalg::Deficiency refactor(const Basis &basis, Timing timing);
    [[nodiscard]] Next replace(const Exchange &exchange, Real pivot);
    [[nodiscard]] Next solve(std::span<Real> x);
    [[nodiscard]] Next solve_transposed(std::span<Real> x);
    const linalg::Lu &lu() const noexcept;
    Tally tally() const noexcept;

  private:
    Offset load(std::span<const Index> header, Timing timing);
    linalg::lu::Update apply(const Exchange &exchange, Real pivot);
    Next answered(std::span<const Real> x);
    Next unstable();
    bool due() const;
    void check_ready() const;

    const Matrix &columns_;
    linalg::Lu lu_;
    Tally tally_;
    Real u_;
    Offset built_ = 0;
    Offset updated_ = 0;
    Offset passes_ = 0;
    bool ready_ = false;
};

}
