#pragma once

#include "core/events/stream.hpp"
#include "core/numbers.hpp"
#include "core/timing/timer.hpp"
#include "linalg/dense/tile.hpp"
#include "linalg/factor/factor.hpp"
#include "linalg/kernel/kernel.hpp"
#include "linalg/numeric/census.hpp"
#include "linalg/numeric/entries.hpp"
#include "linalg/numeric/solve/sweep.hpp"
#include "linalg/numeric/solve/work.hpp"
#include "linalg/order/order.hpp"
#include "linalg/pivot/pivot.hpp"
#include "linalg/scale/scale.hpp"
#include "linalg/shelves/shelves.hpp"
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
                 const symbolic::Settings &symbolic,
                 const Threads &threads);

    Capabilities capabilities() const noexcept override;

    const numeric::Store &factors() const noexcept;
    std::span<const Real> scale() const noexcept;

  private:
    void do_analyse(const Pattern &pattern,
                    const Hints &hints,
                    Report &report,
                    Timing timing) override;
    void do_factor(std::span<const Real> values,
                   Report &report,
                   Timing timing,
                   const Deadline *deadline) override;
    void do_solve(Part part, Tile<Real> block, Timing timing) override;
    bool do_improve() override;

    Permutation order_of(const Pattern &pattern, const Hints &hints, Timing timing);
    symbolic::Statistics statistics_of(Report::Claim claim);
    void rescale(std::span<const Real> values, Timing timing);
    void widen(Index width, Stream stream);
    void lower(numeric::Sweep &sweep, Tile<Real> block, const Timing &timing);
    void upper(numeric::Sweep &sweep, Tile<Real> block, const Timing &timing);

    Bricks bricks_;
    Pivoting::Settings settings_;
    symbolic::Settings symbolic_;
    Pattern pattern_{0, {0}, {}};
    std::optional<symbolic::Tree> tree_;
    std::optional<symbolic::Children> children_;
    numeric::Entries entries_;
    Shelves shelves_;
    numeric::Census census_;
    numeric::Work work_;
    Index width_ = 1;
    Scale scale_;
    std::vector<Real> references_;
    std::vector<signed char> signs_;
    bool hinted_ = false;
};

}
