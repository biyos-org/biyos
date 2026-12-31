#pragma once

#include "core/numbers.hpp"
#include "core/timing/timer.hpp"
#include "linalg/refine/refine.hpp"
#include "linalg/residual/inverse.hpp"
#include "linalg/residual/judge.hpp"
#include "linalg/residual/krylov.hpp"
#include "linalg/residual/operator.hpp"
#include "linalg/residual/residual.hpp"

#include <span>
#include <vector>

namespace biyos::linalg
{

class Classic final : public Refining
{
  private:
    struct Problem
    {
        const Operator &a;
        const Inverse &inverse;
        std::span<const Real> b;
        std::span<Real> x;
        Residual &residual;
        Timing timing;
    };

    struct Held
    {
        Judge::Verdict verdict;
        Index steps;
    };

    void reserve(Index size, Index steps) override;
    Refinement do_refine(const Operator &a,
                         const Inverse &inverse,
                         std::span<const Real> b,
                         std::span<Real> x,
                         const Settings &settings,
                         Residual &residual,
                         Timing timing) override;
    Refinement do_settle(const Operator &a,
                         const Inverse &inverse,
                         std::span<const Real> b,
                         std::span<const Real> leeway,
                         std::span<Real> x,
                         const Settings &settings,
                         Residual &residual,
                         Timing timing) override;
    static bool open(const Held &held, const Settings &settings) noexcept;
    bool improved(const Problem &problem, Index steps, Held &held);
    void correct(const Problem &problem, const Settings &settings, Held &held);
    void extend(const Problem &problem, const Settings &settings, Held &held);

    Judge judge_;
    Krylov krylov_;
    std::vector<Real> previous_;
};

}
