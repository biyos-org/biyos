#pragma once

#include "core/timing/timer.hpp"
#include "linalg/factor/factor.hpp"
#include "linalg/sparse/block.hpp"

namespace biyos::linalg
{

template <typename S>
concept linear_inverse = requires(S &s, Block &block, Timing timing) { s.solve(block, timing); };

class Inverse
{
  public:
    template <linear_inverse S> explicit Inverse(S &s) noexcept : target_(&s), solve_(&solve_of<S>)
    {
    }

    explicit Inverse(LinearSolver &solver) noexcept : target_(&solver), solve_(&solve_all) {}

    void solve(Block &block, Timing timing) const { solve_(target_, block, timing); }

  private:
    using Solve = void (*)(void *, Block &, Timing);

    template <linear_inverse S> static void solve_of(void *s, Block &block, Timing timing)
    {
        static_cast<S *>(s)->solve(block, timing);
    }

    static void solve_all(void *solver, Block &block, Timing timing)
    {
        static_cast<LinearSolver *>(solver)->solve(Part::All, block, timing);
    }

    void *target_;
    Solve solve_;
};

}
