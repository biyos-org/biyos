#pragma once

#include "core/numbers.hpp"
#include "core/numeric/exact.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/options/lookup.hpp"
#include "core/stopping/stopping.hpp"
#include "core/timing/timer.hpp"
#include "ipm/form/problem.hpp"
#include "solver/mpcc/lift.hpp"
#include "solver/mpcc/measure.hpp"
#include "solver/nlp/lagrangian.hpp"
#include "solver/nlp/magnitude.hpp"
#include "solver/result.hpp"

#include <cstddef>
#include <optional>
#include <span>
#include <vector>

namespace biyos::solver::nlp
{

struct Trial
{
    Real objective;
    stopping::Verdict feasibility;
};

struct Excuse
{
    Real gain = 0.0;
    Real allowed = 0.0;
};

struct Evaluated
{
    std::span<const Real> lagrangian;
    Real gradient;
    Real objective;
    stopping::Misses misses;
};

class Recheck
{
  public:
    Recheck(ipm::Problem &problem,
            mpcc::Measure measure,
            Magnitude magnitude,
            const Lookup &lookup);

    const stopping::Report &verify(const Point &point,
                                   stopping::Misses misses,
                                   stopping::Policy &policy,
                                   Timing timing);
    Excuse excuse() const noexcept;
    std::optional<Trial> trial(const Point &point, stopping::Policy &policy, Timing timing);
    Real share(const Point &point);
    void hand_over(Point &point) const noexcept;
    bool distant() const noexcept;

  private:
    stopping::Record take(const Point &point);
    void sharpen(std::span<const Real> x);
    bool blamed(const stopping::Report &report, std::span<const Real> multipliers) const;
    Real stationarity(const Point &point, std::span<const Real> lagrangian);
    stopping::Gaps gaps_of(const Point &point) const noexcept;
    const stopping::Report &judge(const Point &point,
                                  const Evaluated &evaluated,
                                  stopping::Policy &policy,
                                  Timing timing);

    ipm::Problem &problem_;
    Lagrangian lagrangian_;
    mpcc::Measure measure_;
    Magnitude magnitude_;
    ExactSum sum_;
    Tolerances tolerances_;
    std::vector<stopping::Entry> bounds_;
    std::vector<stopping::Entry> rows_;
    std::vector<Real> values_;
    std::vector<Real> multipliers_;
    std::vector<Real> residual_;
    stopping::Record record_;
    std::vector<std::size_t> doubted_;
    bool distant_ = false;
};

void cut(Point &point, mpcc::Prefix prefix);

}
