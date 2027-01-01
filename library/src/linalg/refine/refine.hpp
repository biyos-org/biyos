#pragma once

#include "core/bricks/brick.hpp"
#include "core/numbers.hpp"
#include "core/options/lookup.hpp"
#include "core/options/options.hpp"
#include "core/timing/timer.hpp"
#include "linalg/residual/backward.hpp"
#include "linalg/residual/inverse.hpp"
#include "linalg/residual/judge.hpp"
#include "linalg/residual/operator.hpp"
#include "linalg/residual/residual.hpp"
#include "linalg/sparse/block.hpp"

#include <span>
#include <string_view>
#include <vector>

namespace biyos::linalg
{

struct Refinement
{
    enum class Outcome
    {
        Converged,
        Stalled,
        Capped,
        Refused,
    };

    Index steps;
    Backward backward;
    Outcome outcome;
};

class Refining : public Brick
{
  public:
    static constexpr std::string_view kRole = "refine";
    static constexpr Option kOption = Option::LinalgRefine;

    struct Settings
    {
        Real target;
        Real ratio;
        int cap;
    };

    void prepare(Index size, Index columns, Index steps = 0);
    void forget() noexcept;
    virtual bool refines() const noexcept;

    template <linear_operator A, typename S>
    std::span<const Refinement> refine(const A &a,
                                       S &solver,
                                       const Block &b,
                                       Block &x,
                                       const Settings &settings,
                                       Timing timing)
    {
        return run(Operator(a), Inverse(solver), b, x, settings, timing);
    }

    template <linear_operator A, typename S>
    Refinement settle(const A &a,
                      S &solver,
                      std::span<const Real> b,
                      const Judge::Leeway &leeway,
                      std::span<Real> x,
                      const Settings &settings,
                      Timing timing)
    {
        return run(Operator(a), Inverse(solver), b, leeway, x, settings, timing);
    }

  private:
    void weigh(const Operator &a);
    std::span<const Refinement> run(const Operator &a,
                                    const Inverse &inverse,
                                    const Block &b,
                                    Block &x,
                                    const Settings &settings,
                                    Timing timing);
    Refinement run(const Operator &a,
                   const Inverse &inverse,
                   std::span<const Real> b,
                   const Judge::Leeway &leeway,
                   std::span<Real> x,
                   const Settings &settings,
                   Timing timing);
    virtual void reserve(Index size, Index steps) = 0;
    virtual Refinement do_refine(const Operator &a,
                                 const Inverse &inverse,
                                 std::span<const Real> b,
                                 std::span<Real> x,
                                 const Settings &settings,
                                 Residual &residual,
                                 Timing timing) = 0;
    virtual Refinement do_settle(const Operator &a,
                                 const Inverse &inverse,
                                 std::span<const Real> b,
                                 const Judge::Leeway &leeway,
                                 std::span<Real> x,
                                 const Settings &settings,
                                 Residual &residual,
                                 Timing timing);

    Residual residual_{0};
    bool weighed_ = false;
    std::vector<Refinement> results_;
};

Refining::Settings settings_of(const Lookup &lookup);

}
