#include "bases.hpp"
#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "core/numeric/tolerances.hpp"
#include "programs.hpp"
#include "ready.hpp"
#include "simplex/basis/factor.hpp"
#include "simplex/dual/costs.hpp"
#include "simplex/dual/stage.hpp"
#include "simplex/dual/state.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <cstddef>
#include <limits>
#include <vector>

namespace
{

using biyos::kInfinity;
using biyos::Noisy;
using biyos::Real;
using biyos::to_index;
using biyos::simplex::Next;
using biyos::simplex::dual::Costs;
using biyos::simplex::dual::stage_of;
using biyos::simplex::dual::State;
using biyos::test::at_least;
using biyos::test::basis_with;
using biyos::test::exactly;
using biyos::test::kPositive;
using biyos::test::Program;
using biyos::test::Ready;
using biyos::test::Residual;
using biyos::test::residual_of;

using Reals = std::vector<Real>;

constexpr Real kExact = 1e-13;
constexpr Real kLarge = 1000003.0;

const Program kMixed{
    .variables = {{.cost = 3.0, .range = at_least(2.0), .column = {{0, 1.0}, {1, -2.0}}},
                  {.cost = -1.0, .range = kPositive, .column = {{0, 4.0}, {1, 0.5}}},
                  {.cost = 0.5, .range = {.lower = -1.0, .upper = 1.0}, .column = {{1, 3.0}}}},
    .rows = {{.range = at_least(5.0), .constant = 2.0}, {.range = exactly(-4.0), .constant = -1.0}},
    .constant = 7.0,
};

const Program kSteep{
    .variables = {{.cost = 0.0, .range = kPositive, .column = {{0, kLarge}, {1, kLarge + 1.0}}},
                  {.cost = 0.0, .range = kPositive, .column = {{0, kLarge - 1.0}, {1, kLarge}}}},
    .rows = {{.range = exactly(1.0)}, {.range = exactly(1.0)}},
};

const Program kRounded{
    .variables = {{.cost = 0.1, .range = kPositive, .column = {{0, 1.0}}},
                  {.cost = 0.3, .range = kPositive, .column = {{0, 3.0}}},
                  {.cost = 0.3 + 1e-12, .range = kPositive, .column = {{0, 3.0}}}},
    .rows = {{.range = at_least(1.0)}},
};

const Program kNear{
    .variables = {{.cost = 1.0, .range = kPositive, .column = {{0, 1.0}}},
                  {.cost = 1.0 + 0x1p-52, .range = kPositive, .column = {{0, 1.0}}}},
    .rows = {{.range = at_least(1.0)}},
};

State state_at(Ready &ready, const Reals &x)
{
    State state(ready.form);
    for (std::size_t j = 0; j < x.size(); ++j)
    {
        state.place(to_index(j), x[j]);
    }
    biyos::simplex::Run &run = ready.run;
    const Costs costs(ready.form, run.tolerances);
    EXPECT_EQ(state.price(costs, run.basis, run.factor), Next::Continue);
    EXPECT_EQ(state.settle(stage_of(ready.form), run.basis, run.factor), Next::Continue);
    return state;
}

}

TEST(StateTest, Residual)
{
    Ready ready(kMixed, basis_with(2, 5, {0, 1}));
    const State state = state_at(ready, {0.0, 0.0, -1.0, 5.0, -4.0});
    const Residual residual = residual_of(kMixed, state.point());
    EXPECT_LE(residual.values, kExact);
    EXPECT_EQ(state.d(0), 0.0);
    EXPECT_EQ(state.d(1), 0.0);
    EXPECT_EQ(state.x(2), -1.0);
    EXPECT_EQ(state.x(3), 5.0);
    const Noisy objective = state.objective(stage_of(ready.form));
    EXPECT_NEAR(objective.value, residual.objective, kExact);
    EXPECT_GT(objective.noise, 0.0);
    EXPECT_LT(objective.noise, kExact);
}

TEST(StateTest, Error)
{
    Ready ready(kSteep, basis_with(2, 4, {0, 1}));
    const State state = state_at(ready, {0.0, 0.0, 1.0, 1.0});
    const Real first = state.error(Reals{kLarge, 1.0 - kLarge});
    const Real second = state.error(Reals{-1.0 - kLarge, kLarge});
    EXPECT_GT(std::abs(state.x(0) - 1.0), 1e-9);
    EXPECT_LE(std::abs(state.x(0) - 1.0), first);
    EXPECT_LE(std::abs(state.x(1) + 1.0), second);
    EXPECT_LT(first, 1e-1);
    EXPECT_EQ(state.error(Reals{0.0, 0.0}), 0.0);
}

TEST(StateTest, Cancelled)
{
    Ready ready(kRounded, basis_with(1, 4, {0}));
    const State state = state_at(ready, {0.0, 0.0, 0.0, 1.0});
    EXPECT_NE(0.3 - 3.0 * 0.1, 0.0);
    EXPECT_EQ(state.d(1), 0.0);
    EXPECT_NEAR(state.d(2), 1e-12, 1e-15);
    EXPECT_EQ(state.d(3), state.point().y[0]);
}

TEST(StateTest, Near)
{
    Ready ready(kNear, basis_with(1, 3, {0}));
    EXPECT_EQ(state_at(ready, {0.0, 0.0, 1.0}).d(1), 0.0);
}

TEST(StateTest, Travelled)
{
    Ready ready(kRounded, basis_with(1, 4, {0}));
    State state = state_at(ready, {0.0, 0.0, 0.0, 1.0});
    const Real before = state.d(3);
    const Real still = state.noise(0.0, 3);
    const Reals ahead{0.0, -3.0, -3.0, 1.0};
    const Reals back{0.0, 3.0, 3.0, -1.0};
    state.slide(ahead, Reals{1.0}, 1e8 / 3.0);
    state.slide(back, Reals{-1.0}, 1e8 / 3.0);
    const Real moved = std::abs(state.d(3) - before);
    EXPECT_GT(moved, still);
    EXPECT_LE(moved, state.noise(0.0, 3));
    EXPECT_LT(state.noise(0.0, 3), 1e-6);
}

TEST(StateTest, Moved)
{
    Ready ready(kMixed, basis_with(2, 5, {0, 1}));
    State state = state_at(ready, {0.0, 0.0, -1.0, 5.0, -4.0});
    const Real first = state.x(0);
    const Real second = state.x(1);
    state.lower(ready.run.basis.header(), Reals{2.0, -1.0}, 0.5);
    EXPECT_EQ(state.x(0), first - 1.0);
    EXPECT_EQ(state.x(1), second + 0.5);
    state.charge(2, 9.0);
    EXPECT_EQ(state.d(2), 9.0);
    EXPECT_TRUE(state.finite());
    state.charge(2, std::numeric_limits<Real>::quiet_NaN());
    EXPECT_FALSE(state.finite());
}

TEST(StateTest, Unbounded)
{
    Ready ready(kMixed, basis_with(2, 5, {0, 1}));
    biyos::simplex::Run &run = ready.run;
    State state(ready.form);
    state.place(3, kInfinity);
    EXPECT_EQ(state.settle(stage_of(ready.form), run.basis, run.factor), Next::Reject);
    EXPECT_FALSE(state.finite());
}
