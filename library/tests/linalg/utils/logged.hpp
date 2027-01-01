#pragma once

#include "core/numbers.hpp"
#include "core/timing/timer.hpp"
#include "linalg/refine/refine.hpp"
#include "linalg/residual/inverse.hpp"
#include "linalg/residual/judge.hpp"
#include "linalg/residual/operator.hpp"
#include "linalg/residual/residual.hpp"
#include "linalg/sparse/block.hpp"

#include <algorithm>
#include <memory>
#include <span>
#include <utility>

namespace biyos::test
{

class Logged final : public linalg::Refining
{
  public:
    struct Log
    {
        bool refusing = false;
        int settles = 0;
    };

    Logged(std::unique_ptr<linalg::Refining> inner, Log &log) : inner_(std::move(inner)), log_(log)
    {
    }

  private:
    void reserve(Index size, Index steps) override
    {
        inner_->prepare(size, 1, steps);
        rhs_ = linalg::Block(size, 1);
        solution_ = linalg::Block(size, 1);
    }

    linalg::Refinement do_refine(const linalg::Operator &a,
                                 const linalg::Inverse &inverse,
                                 std::span<const Real> b,
                                 std::span<Real> x,
                                 const Settings &settings,
                                 linalg::Residual &,
                                 Timing timing) override
    {
        std::ranges::copy(b, rhs_.values().begin());
        std::ranges::copy(x, solution_.values().begin());
        const linalg::Refinement refinement =
            inner_->refine(a, inverse, rhs_, solution_, settings, timing).front();
        std::ranges::copy(solution_.values(), x.begin());
        return refinement;
    }

    linalg::Refinement do_settle(const linalg::Operator &a,
                                 const linalg::Inverse &inverse,
                                 std::span<const Real> b,
                                 const linalg::Judge::Leeway &leeway,
                                 std::span<Real> x,
                                 const Settings &settings,
                                 linalg::Residual &,
                                 Timing timing) override
    {
        ++log_.settles;
        if (log_.refusing)
        {
            return {.steps = 0, .backward = {}, .outcome = linalg::Refinement::Outcome::Refused};
        }
        return inner_->settle(a, inverse, b, leeway, x, settings, timing);
    }

    std::unique_ptr<linalg::Refining> inner_;
    Log &log_;
    linalg::Block rhs_{0, 1};
    linalg::Block solution_{0, 1};
};

}
