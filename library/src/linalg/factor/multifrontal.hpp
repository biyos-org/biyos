#pragma once

#include "core/events/stream.hpp"
#include "core/numbers.hpp"
#include "core/timing/timer.hpp"
#include "linalg/dense/tile.hpp"
#include "linalg/factor/factor.hpp"
#include "linalg/kernel/kernel.hpp"
#include "linalg/numeric/budget.hpp"
#include "linalg/numeric/census.hpp"
#include "linalg/numeric/entries.hpp"
#include "linalg/numeric/pass.hpp"
#include "linalg/numeric/split.hpp"
#include "linalg/numeric/stack.hpp"
#include "linalg/numeric/store.hpp"
#include "linalg/numeric/sweep.hpp"
#include "linalg/numeric/work.hpp"
#include "linalg/order/order.hpp"
#include "linalg/pivot/pivot.hpp"
#include "linalg/scale/scale.hpp"
#include "linalg/sparse/pattern.hpp"
#include "linalg/symbolic/analyse.hpp"
#include "linalg/symbolic/forest.hpp"

#include <memory>
#include <optional>
#include <span>
#include <vector>

namespace biyos::linalg
{

class Multifrontal final : public LinearSolver
{
  public:
    struct Bricks
    {
        std::unique_ptr<Scaling> scaling;
        std::unique_ptr<Ordering> ordering;
        std::unique_ptr<Pivoting> pivoting;
        std::unique_ptr<Kernel> kernel;
    };

    Multifrontal(Bricks bricks,
                 const Pivoting::Settings &settings,
                 const symbolic::Settings &symbolic);

    Capabilities capabilities() const noexcept override;

    const numeric::Store &factors() const noexcept;
    std::span<const Real> scale() const noexcept;

  private:
    void do_analyse(const Pattern &pattern,
                    const Hints &hints,
                    Report &report,
                    Timing timing) override;
    void do_factor(std::span<const Real> values, Report &report, Timing timing) override;
    void do_solve(Part part, Tile<Real> block, Timing timing) override;
    bool do_improve() override;

    Permutation order_of(const Pattern &pattern, const Hints &hints, Timing timing);
    void reserve(const numeric::Room &room);
    numeric::Outcome pass(std::span<const Real> values);
    symbolic::Statistics statistics_of(Report::Claim claim);
    void rescale(std::span<const Real> values, Timing timing);
    void widen(Stream stream);
    void lower(numeric::Sweep &sweep, Tile<Real> block, const Timing &timing);
    void upper(numeric::Sweep &sweep, Tile<Real> block, const Timing &timing);

    Bricks bricks_;
    Pivoting::Settings settings_;
    symbolic::Settings symbolic_;
    Pattern pattern_{0, {0}, {}};
    std::optional<symbolic::Tree> tree_;
    std::optional<symbolic::Children> children_;
    numeric::Entries entries_;
    numeric::Split split_;
    numeric::Budget budget_;
    numeric::Store store_;
    numeric::Stack stack_;
    numeric::Scratch scratch_;
    numeric::Census census_;
    numeric::Work work_;
    std::vector<Real> scale_;
    std::vector<signed char> signs_;
    bool hinted_ = false;
};

}
