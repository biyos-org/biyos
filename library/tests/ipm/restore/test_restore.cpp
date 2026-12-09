#include "core/env/env.hpp"
#include "core/numbers.hpp"
#include "core/options/lookup.hpp"
#include "core/options/options.hpp"
#include "core/timing/timer.hpp"
#include "failure.hpp"
#include "ipm/block/blocks.hpp"
#include "ipm/form/form.hpp"
#include "ipm/form/iterate.hpp"
#include "ipm/restore/restore.hpp"
#include "ipm/restore/unrestored.hpp"
#include "problems.hpp"
#include "quadratic.hpp"

#include <gtest/gtest.h>

#include <vector>

namespace
{

using biyos::Env;
using biyos::Lookup;
using biyos::Options;
using biyos::Real;
using biyos::Timing;
using biyos::TimingTree;
using biyos::ipm::Blocks;
using biyos::ipm::Form;
using biyos::ipm::Iterate;
using biyos::ipm::Unrestored;
using biyos::test::circle;
using biyos::test::failure;
using biyos::test::Quadratic;

constexpr Real kExact = 1e-12;
constexpr Real kMu = 0.1;

class RestorationTest : public testing::Test
{
  protected:
    Env env;
    Options options{env};
    Lookup lookup{options};
    TimingTree tree;
    Timing timing{env.stream(), tree};
};

}

TEST_F(RestorationTest, Unprepared)
{
    Quadratic problem = circle();
    Form form = Form::build(problem, lookup, timing);
    Iterate point(form.counts(), Blocks(form).size());
    std::vector<Real> x(point.x.size());
    std::vector<Real> s(point.s.size());
    Unrestored none;
    EXPECT_EQ(failure([&] { none.start({.point = point, .residual = {}, .mu = 1.0}, point); }),
              "internal error: restore: start before prepare");
    EXPECT_EQ(failure([&] { none.recover(point, x, s); }),
              "internal error: restore: recover before prepare");
}

TEST_F(RestorationTest, None)
{
    Quadratic problem = circle();
    Form form = Form::build(problem, lookup, timing);
    Unrestored none;
    EXPECT_EQ(none.prepare(form, timing), nullptr);
    Iterate point(form.counts(), Blocks(form).size());
    EXPECT_NEAR(none.start({.point = point, .residual = {}, .mu = kMu}, point), kMu, kExact);
}
