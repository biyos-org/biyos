#include "bound.hpp"
#include "convex.hpp"
#include "core/numbers.hpp"
#include "model/model.hpp"
#include "random.hpp"
#include "relax/prover.hpp"
#include "solver/nlp/bound.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <utility>
#include <vector>

namespace
{

using biyos::ObjectiveSense;
using biyos::Real;
using biyos::relax::Prover;
using biyos::solver::nlp::Estimate;
using biyos::solver::nlp::Proved;
using biyos::solver::nlp::Region;
using biyos::test::draw_convex;
using biyos::test::Drawn;
using biyos::test::Engine;
using biyos::test::Harness;
using biyos::test::kReach;
using biyos::test::unit;

constexpr int kModels = 200;
constexpr int kDraws = 10;
constexpr Real kRounding = 1e-12;
constexpr Real kTight = 1e-7;

std::vector<Real> spread(Engine &engine, std::size_t size)
{
    std::vector<Real> values(size);
    std::ranges::generate(values, [&] { return kReach * (2.0 * unit(engine) - 1.0); });
    return values;
}

Proved proved_by(Prover &prover, Harness &harness)
{
    const Proved flags = harness.proved(prover.objective());
    for (std::size_t i = 0; i < harness.sides.size(); ++i)
    {
        harness.sides[i] = prover.sides(biyos::to_index(i));
    }
    return flags;
}

class Trial
{
  public:
    Trial(Drawn drawn, ObjectiveSense sense)
        : sign_(sense == ObjectiveSense::Minimize ? 1.0 : -1.0), optimum_(drawn.optimum),
          scale_(1.0 + std::abs(drawn.optimum)), harness_(std::move(drawn.model), Region::Exact),
          prover_(harness_.model, harness_.env.registry(), harness_.lookup, harness_.timing),
          flags_(proved_by(prover_, harness_))
    {
    }

    Real margin(const std::vector<Real> &x, const std::vector<Real> &rows)
    {
        const Estimate found = harness_.estimate(flags_, x, rows);
        EXPECT_TRUE(found.proved);
        EXPECT_FALSE(harness_.bound(flags_).infeasible(harness_.node(x, rows), harness_.timing));
        return (optimum_ - sign_ * found.value) / scale_;
    }

  private:
    Real sign_;
    Real optimum_;
    Real scale_;
    Harness harness_;
    Prover prover_;
    Proved flags_;
};

TEST(RandomTest, Convex)
{
    Engine engine(20261230);
    for (int k = 0; k < kModels; ++k)
    {
        SCOPED_TRACE(k);
        const ObjectiveSense sense =
            k % 2 == 0 ? ObjectiveSense::Minimize : ObjectiveSense::Maximize;
        const Drawn drawn = draw_convex(engine, sense);
        Trial trial(drawn, sense);
        const Real best = trial.margin(drawn.x, drawn.rows);
        EXPECT_GE(best, -kRounding);
        EXPECT_LE(best, kTight);
        for (int draw = 0; draw < kDraws; ++draw)
        {
            const std::vector<Real> x = spread(engine, drawn.x.size());
            EXPECT_GE(trial.margin(x, drawn.rows), -kRounding);
            EXPECT_GE(trial.margin(x, spread(engine, drawn.rows.size())), -kRounding);
        }
    }
}

}
