#include "ipm/newton/leeway.hpp"

#include "core/env/env.hpp"
#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/options/lookup.hpp"
#include "core/timing/timer.hpp"
#include "environment.hpp"
#include "ipm/block/blocks.hpp"
#include "ipm/form/form.hpp"
#include "ipm/form/iterate.hpp"
#include "ipm/form/residuals.hpp"
#include "quadratic.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <memory>
#include <vector>

namespace
{

using biyos::Env;
using biyos::kInfinity;
using biyos::Lookup;
using biyos::Real;
using biyos::Timing;
using biyos::TimingTree;
using biyos::Tolerances;
using biyos::ipm::Blocks;
using biyos::ipm::Form;
using biyos::ipm::Iterate;
using biyos::ipm::Leeway;
using biyos::ipm::measure_noise;
using biyos::ipm::Residuals;
using biyos::ipm::Values;
using biyos::ipm::Violation;
using biyos::test::Bound;
using biyos::test::linalg_env;
using biyos::test::Quadratic;
using biyos::test::Row;

Quadratic scaled()
{
    const std::vector<Bound> variables(2, {.lower = 0.0, .upper = kInfinity});
    const std::vector<Row> rows{{.function = {.linear = {1.0, 1.0}, .quadratic = {}},
                                 .bound = {.lower = -kInfinity, .upper = 1e4}},
                                {.function = {.linear = {1.0, -1.0}, .quadratic = {}},
                                 .bound = {.lower = 1.0, .upper = 1.0}}};
    return {{.linear = {1.0, 1.0}, .quadratic = {}}, variables, rows};
}

void expect_same(const Residuals &actual, const Residuals &expected)
{
    EXPECT_EQ(actual.primal, expected.primal);
    EXPECT_EQ(actual.dual.x, expected.dual.x);
    EXPECT_EQ(actual.dual.s, expected.dual.s);
}

class LeewayTest : public testing::Test
{
  protected:
    void SetUp() override
    {
        iterate_.x.assign(iterate_.x.size(), 1.0);
        iterate_.lambda.assign(iterate_.lambda.size(), 1.0);
        iterate_.w.assign(iterate_.w.size(), 1.0);
        form_.evaluate(iterate_.x, values_, timing_);
        measure_noise(form_, blocks_, values_, iterate_, tolerances_, noise_);
        leeway_.measure(values_, iterate_);
    }

    void fill(Real primal, Real dual)
    {
        residuals_.primal.assign(residuals_.primal.size(), primal);
        residuals_.dual.x.assign(residuals_.dual.x.size(), 0.0);
        residuals_.dual.s.assign(residuals_.dual.s.size(), 0.0);
        residuals_.dual.x.back() = -dual;
    }

    std::unique_ptr<Env> env_ = linalg_env();
    Lookup lookup_{env_->options()};
    Tolerances tolerances_{lookup_};
    TimingTree tree_;
    Timing timing_{env_->stream(), tree_};
    Quadratic model_ = scaled();
    Form form_ = Form::build(model_, lookup_, timing_);
    Blocks blocks_{form_};
    Values values_ = form_.values();
    Iterate iterate_{form_.counts(), blocks_.size()};
    Residuals residuals_{form_.counts(), blocks_.size()};
    Residuals noise_{form_.counts(), blocks_.size()};
    Residuals nothing_{form_.counts(), blocks_.size()};
    Leeway leeway_{form_, blocks_, tolerances_};
};

}

TEST_F(LeewayTest, Shift)
{
    EXPECT_DOUBLE_EQ(Leeway::shift(3.0, 1e4), Leeway::kShare * 3e-4);
    EXPECT_DOUBLE_EQ(Leeway::shift(3.0, 1e-4), Leeway::kShare * 3.0);
    EXPECT_EQ(Leeway::shift(0.0, 1e4), 0.0);
}

TEST_F(LeewayTest, Noise)
{
    fill(0.0, 0.0);
    const Leeway::Grant &granted = leeway_.grant(residuals_);
    expect_same(granted.floor, noise_);
    expect_same(granted.share, nothing_);
}

TEST_F(LeewayTest, Rows)
{
    fill(3.0, 0.0);
    const Violation violation(form_, tolerances_);
    const Real total = Leeway::kShare * violation.norm(residuals_.primal);
    const Leeway::Grant &granted = leeway_.grant(residuals_);
    for (std::size_t i = 0; i < granted.share.primal.size(); ++i)
    {
        EXPECT_DOUBLE_EQ(granted.share.primal[i], total * violation.weights()[i]);
    }
    expect_same(granted.floor, noise_);
    EXPECT_EQ(granted.share.dual.x, nothing_.dual.x);
    EXPECT_EQ(granted.share.dual.s, nothing_.dual.s);
}

TEST_F(LeewayTest, Duals)
{
    fill(0.0, 5.0);
    const Leeway::Grant &granted = leeway_.grant(residuals_);
    const std::vector<Real> x(noise_.dual.x.size(), Leeway::kShare * 5.0);
    const std::vector<Real> s(noise_.dual.s.size(), Leeway::kShare * 5.0);
    EXPECT_EQ(granted.floor.dual.x, x);
    EXPECT_EQ(granted.floor.dual.s, s);
    EXPECT_EQ(granted.floor.primal, noise_.primal);
    expect_same(granted.share, nothing_);
}
