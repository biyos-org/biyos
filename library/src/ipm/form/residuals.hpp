#pragma once

#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/stopping/stopping.hpp"
#include "core/timing/timer.hpp"
#include "ipm/block/blocks.hpp"
#include "ipm/form/form.hpp"
#include "ipm/form/iterate.hpp"
#include "ipm/form/problem.hpp"

#include <optional>
#include <span>
#include <vector>

namespace biyos::ipm
{

struct Parts
{
    std::vector<Real> x;
    std::vector<Real> s;
};

struct Residuals
{
    Residuals(Counts counts, Index duals);

    Parts dual;
    std::vector<Real> primal;
    std::vector<Real> scratch;
    std::vector<Real> gaps;
};

class Violation
{
  public:
    Violation(const Form &form, const Tolerances &tolerances);

    std::span<const Real> weights() const noexcept;
    Real norm(std::span<const Real> primal) const noexcept;
    Real price(std::span<const Real> lambda) const noexcept;
    Real noise(const Form &form,
               const Values &values,
               const Iterate &iterate,
               std::span<Real> magnitudes) const noexcept;

  private:
    std::vector<Real> weights_;
    Tolerances tolerances_;
};

void slopes(const Form &form, const Values &values, const Iterate &iterate, std::span<Real> out);
void primal(const Form &form,
            std::span<const Real> rows,
            std::span<const Real> s,
            std::span<Real> out) noexcept;
std::vector<stopping::Entry> entries_of(const Bounds &bounds);
void measure(const Form &form,
             const Blocks &blocks,
             const Values &values,
             const Iterate &iterate,
             Real mu,
             Residuals &residuals,
             Timing timing);

class Recorder
{
  public:
    Recorder(const Form &form, const Blocks &blocks);

    stopping::Record record(const Values &values,
                            const Iterate &iterate,
                            const Residuals &residuals,
                            Timing timing);

  private:
    Real charge(const Iterate &iterate) noexcept;
    stopping::Ray ray_of(const Values &values,
                         const Iterate &iterate,
                         const Residuals &residuals) noexcept;

    const Form &form_;
    const Blocks &blocks_;
    bool linear_;
    std::optional<Real> coefficient_;
    std::vector<Real> x_;
    std::vector<Real> u_;
    std::vector<Real> gaps_;
    Parts net_;
    std::vector<Real> charges_;
    std::vector<Real> ray_residual_;
    std::vector<stopping::Entry> bounds_;
    std::vector<stopping::Entry> rows_;
};

}
