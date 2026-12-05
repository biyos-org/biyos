#include "core/env/env.hpp"
#include "core/numbers.hpp"
#include "core/timing/timer.hpp"
#include "ipm/form/form.hpp"
#include "ipm/form/iterate.hpp"
#include "ipm/globalize/globalize.hpp"
#include "ipm/globalize/unguarded.hpp"
#include "ipm/step/step.hpp"
#include "spans.hpp"

#include <gtest/gtest.h>

namespace
{

using biyos::Env;
using biyos::TimingTree;
using biyos::ipm::Accepted;
using biyos::ipm::Iterate;
using biyos::ipm::Unguarded;
using biyos::test::Spans;
using biyos::test::spans;

}

TEST(GlobalizationTest, Unguarded)
{
    Env env;
    TimingTree tree;
    const Iterate iterate({.variables = 1, .rows = 0, .slacks = 0}, 1);
    Unguarded none;
    const Accepted accepted =
        none.accept(iterate, iterate, {.primal = 0.5, .dual = 0.25}, {env.stream(), tree});
    EXPECT_EQ(accepted.lengths.primal, 0.5);
    EXPECT_EQ(accepted.lengths.dual, 0.25);
    EXPECT_EQ(accepted.trials, 1);
    EXPECT_EQ(spans(tree, TimingTree::kNone), (Spans{{"globalize", 1}}));
}
