#pragma once

#include "core/numbers.hpp"
#include "core/numeric/exact.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/stopping/stopping.hpp"
#include "core/timing/timer.hpp"
#include "ipm/block/blocks.hpp"
#include "ipm/form/form.hpp"
#include "ipm/form/iterate.hpp"
#include "ipm/form/problem.hpp"

#include <cstddef>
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
    Real slope(const Form &form,
               const Values &values,
               const Iterate &direction,
               std::span<const Real> primal,
               std::span<Real> change) const noexcept;
    Real noise(const Form &form,
               const Values &values,
               const Iterate &iterate,
               std::span<Real> magnitudes) const noexcept;

  private:
    std::vector<Real> weights_;
    Tolerances tolerances_;
};

Parts parts_of(Counts counts);
void slopes(const Form &form, const Values &values, const Iterate &iterate, std::span<Real> out);
void primal(const Form &form,
            std::span<const Real> rows,
            std::span<const Real> s,
            std::span<Real> out) noexcept;
Real stationarity_of(const Parts &dual) noexcept;
Real stationarity_of(const Parts &dual, const Parts &rounding) noexcept;
std::vector<stopping::Entry> entries_of(const Bounds &bounds);
std::vector<stopping::Entry> entries_of(const Records &records);
void measure(const Form &form,
             const Blocks &blocks,
             const Values &values,
             const Iterate &iterate,
             Real mu,
             Residuals &residuals,
             Timing timing);
void measure_noise(const Form &form,
                   const Blocks &blocks,
                   const Values &values,
                   const Iterate &iterate,
                   const Tolerances &tolerances,
                   Residuals &noise) noexcept;
void measure_rounding(const Form &form,
                      const Blocks &blocks,
                      const Values &values,
                      const Iterate &iterate,
                      Residuals &rounding) noexcept;

enum class Proof
{
    Global,
    Local,
    Open
};

struct Evidence
{
    stopping::Pull pull;
    stopping::Pull rows;
    Real fall = 0.0;

    Real share() const noexcept;
    Real excess() const noexcept;
    Proof proof() const noexcept;
};

class Recorder
{
  public:
    Recorder(const Form &form, const Blocks &blocks, const Tolerances &tolerances);

    stopping::Record record(const Values &values,
                            const Iterate &iterate,
                            const Residuals &residuals,
                            Timing timing);
    stopping::Record beyond(stopping::Record record,
                            const Residuals &residuals,
                            const Residuals &rounding) noexcept;
    bool within(std::span<const Real> rounding) const noexcept;
    Real held_gap() const noexcept;
    const Parts &net() const noexcept;
    std::span<const Real> loose(std::span<const Real> lambda) noexcept;
    stopping::Gaps priced(const Iterate &prices) noexcept;
    Evidence evidence(const Values &values, const Iterate &iterate, Timing timing);
    Real share(const Values &values, std::span<const Real> x) noexcept;

  private:
    struct Farkas
    {
        std::vector<Real> rows;
        std::vector<Real> residual;
    };

    void place(const Values &values, std::span<const Real> x) noexcept;
    Real charge() noexcept;
    stopping::Gaps gaps_of(const Parts &net, std::span<const Real> lambda) const noexcept;
    Real support() const noexcept;
    stopping::Ray ray_of(const Values &values, const Iterate &iterate) noexcept;
    Real slope_of(const Values &values, std::size_t variable);

    const Form &form_;
    const Blocks &blocks_;
    Tolerances tolerances_;
    bool linear_;
    std::optional<Real> coefficient_;
    std::vector<Real> x_;
    std::vector<Real> u_;
    std::vector<Real> gaps_;
    Parts net_;
    Parts prices_;
    std::vector<Real> charges_;
    std::vector<Real> margins_;
    std::vector<Real> loose_;
    Farkas farkas_;
    ExactSum sum_;
    std::vector<stopping::Entry> bounds_;
    std::vector<stopping::Entry> rows_;
    std::vector<stopping::Entry> near_;
};

}
