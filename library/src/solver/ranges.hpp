#pragma once

#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/timing/timer.hpp"
#include "expr/analysis/intervals/interval.hpp"
#include "expr/analysis/intervals/reading.hpp"
#include "ipm/form/problem.hpp"
#include "model/model.hpp"
#include "solver/nlp/build/problem.hpp"

#include <span>
#include <vector>

namespace biyos::solver
{

enum class Existence
{
    Refuted,
    Unknown,
    Proved,
};

class Ranges
{
  public:
    explicit Ranges(const Model &model, Reading reading = Reading::Exact);

    void place(const ipm::Bounds &box, const Tolerances &tolerances);
    Interval of(Index function) const;
    Interval margin(Index function, Real side) const;
    bool polynomial(Index function) const;
    std::vector<Existence> existence() const;
    std::vector<Interval> proved() const;
    bool reaches(Index function, Real lower, Real upper) const;
    std::span<const Interval> box() const noexcept;
    std::span<const Interval> nodes() const noexcept;

  private:
    const Model &model_;
    Reading reading_;
    std::vector<bool> covered_;
    std::vector<Interval> box_;
    std::vector<Interval> nodes_;
};

bool crossed(const ipm::Bounds &box) noexcept;
bool vacant(const nlp::Problem &problem,
            const ipm::Bounds &box,
            Ranges &ranges,
            const Tolerances &tolerances,
            Timing timing);

}
