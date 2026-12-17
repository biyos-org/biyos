#include "core/env/env.hpp"
#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "core/options/lookup.hpp"
#include "core/options/options.hpp"
#include "core/timing/timer.hpp"
#include "failure.hpp"
#include "ipm/form/form.hpp"
#include "ipm/form/iterate.hpp"
#include "ipm/hessian/exact.hpp"
#include "quadratic.hpp"
#include "spans.hpp"

#include <gtest/gtest.h>

#include <span>
#include <vector>

namespace
{

using biyos::Env;
using biyos::kInfinity;
using biyos::Lookup;
using biyos::Options;
using biyos::Real;
using biyos::Timing;
using biyos::TimingTree;
using biyos::ipm::Exact;
using biyos::ipm::Form;
using biyos::ipm::Iterate;
using biyos::test::Bound;
using biyos::test::failure;
using biyos::test::Quadratic;
using biyos::test::Row;
using biyos::test::Spans;
using biyos::test::spans;
using biyos::test::top;

using Reals = std::vector<Real>;

Quadratic curved()
{
    const std::vector<Bound> variables{{.lower = -kInfinity, .upper = kInfinity},
                                       {.lower = -kInfinity, .upper = kInfinity}};
    const std::vector<Row> rows{
        {.function = {.linear = {1.0, 0.0}, .quadratic = {4.0, 0.0, 0.0, 8.0}},
         .bound = {.lower = 1.0, .upper = 1.0}}};
    return {{.linear = {0.0, 0.0}, .quadratic = {2.0, 1.0, 1.0, 3.0}}, variables, rows};
}

class ExactTest : public testing::Test
{
  protected:
    void SetUp() override
    {
        iterate.x = {0.5, -1.0};
        iterate.lambda = {0.25};
        form.evaluate(iterate.x, values, timing);
    }

    Env env;
    Options options{env};
    TimingTree tree;
    Timing timing{env.stream(), tree};
    Quadratic problem = curved();
    Form form = Form::build(problem, Lookup(options), timing);
    Iterate iterate{form.counts(), 0};
    biyos::ipm::Values values = form.values();
    Exact exact;
};

}

TEST_F(ExactTest, Lagrangian)
{
    exact.prepare(form);
    const std::span<const Real> hessian = exact.evaluate(iterate, values, timing).value();
    EXPECT_EQ(Reals(hessian.begin(), hessian.end()), (Reals{1.0, 1.0, 1.0}));
}

TEST_F(ExactTest, Overflow)
{
    exact.prepare(form);
    iterate.lambda = {1e308};
    EXPECT_FALSE(exact.evaluate(iterate, values, timing).has_value());
}

TEST_F(ExactTest, Timing)
{
    exact.prepare(form);
    TimingTree timings;
    exact.evaluate(iterate, values, {env.stream(), timings});
    EXPECT_EQ(spans(timings, TimingTree::kNone), (Spans{{"hessian", 1}}));
    EXPECT_EQ(spans(timings, top(timings, "hessian")), (Spans{{"lagrangian", 1}}));
}

TEST_F(ExactTest, Unprepared)
{
    EXPECT_EQ(failure([&] { exact.evaluate(iterate, values, timing); }),
              "internal error: hessian: evaluate before prepare");
}
