#include "linalg/residual/residual.hpp"

#include "core/env/env.hpp"
#include "core/numbers.hpp"
#include "core/numeric/identical.hpp"
#include "core/options/lookup.hpp"
#include "core/timing/timer.hpp"
#include "entries.hpp"
#include "environment.hpp"
#include "linalg/factor/factor.hpp"
#include "linalg/residual/backward.hpp"
#include "linalg/residual/inverse.hpp"
#include "linalg/residual/operator.hpp"
#include "linalg/residual/symmetric.hpp"
#include "linalg/sparse/block.hpp"
#include "linalg/sparse/matrix.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <memory>
#include <vector>

namespace
{

using biyos::Env;
using biyos::identical;
using biyos::Lookup;
using biyos::Real;
using biyos::Timing;
using biyos::TimingTree;
using biyos::linalg::Backward;
using biyos::linalg::Block;
using biyos::linalg::Inverse;
using biyos::linalg::LinearSolver;
using biyos::linalg::Matrix;
using biyos::linalg::Operator;
using biyos::linalg::Part;
using biyos::linalg::Residual;
using biyos::linalg::Symmetric;
using biyos::test::assemble;
using biyos::test::linalg_env;

class ResidualTest : public testing::Test
{
  protected:
    std::unique_ptr<Env> env_ = linalg_env();
    TimingTree tree_;
    Timing timing_{env_->stream(), tree_};
    Matrix matrix_ = assemble(2, {{0, 0, 2.0}, {1, 0, 1.0}, {1, 1, -3.0}});
    Symmetric symmetric_{matrix_};
    Operator a_{symmetric_};
    std::vector<Real> b_{5.0, -5.0};
    std::vector<Real> x_{1.0, 2.0};
};

}

TEST_F(ResidualTest, Size)
{
    EXPECT_EQ(Residual(3).size(), 3);
}

TEST_F(ResidualTest, Measure)
{
    Residual residual(2);
    residual.weigh(a_);
    const Backward backward = residual.measure(a_, b_, x_);
    EXPECT_TRUE(identical(backward.omega1, 1.0 / 9.0));
    EXPECT_TRUE(identical(backward.omega2, 0.0));
}

TEST_F(ResidualTest, Signed)
{
    Residual residual(2);
    residual.weigh(a_);
    const std::vector<Real> b{-5.0, 5.0};
    const std::vector<Real> x{-1.0, -2.0};
    const Backward backward = residual.measure(a_, b, x);
    EXPECT_TRUE(identical(backward.omega1, 1.0 / 9.0));
    EXPECT_TRUE(identical(backward.omega2, 0.0));
}

TEST_F(ResidualTest, Weigh)
{
    const Matrix diagonal = assemble(2, {{0, 0, 2.0}, {1, 1, -3.0}});
    const Symmetric symmetric(diagonal);
    const Operator a(symmetric);
    Residual residual(2);
    residual.weigh(a);
    const std::vector<Real> b{0x1p-60, 3.0};
    const std::vector<Real> x{0.0, -1.0};
    const Backward backward = residual.measure(a, b, x);
    EXPECT_TRUE(identical(backward.omega1, 0.0));
    EXPECT_TRUE(identical(backward.omega2, 0x1p-61));
}

TEST_F(ResidualTest, Spread)
{
    const Matrix matrix =
        assemble(4, {{0, 0, 2.0}, {1, 1, 3.0}, {2, 2, 4.0}, {3, 0, 1.0}, {3, 3, -1.0}});
    const Symmetric symmetric(matrix);
    const Operator a(symmetric);
    Residual residual(4);
    residual.weigh(a);
    const std::vector<Real> b{0.0, 6.0, 4.0, 0x1p-60};
    const std::vector<Real> x{0.0, 2.0, 1.0, 0.0};
    const Backward backward = residual.measure(a, b, x);
    EXPECT_TRUE(identical(backward.omega1, 0.0));
    EXPECT_TRUE(identical(backward.omega2, 0x1p-62));
}

TEST_F(ResidualTest, Values)
{
    Residual residual(2);
    residual.weigh(a_);
    residual.measure(a_, b_, x_);
    const std::vector<Real> expected{5.0 - 4.0, -5.0 + 5.0};
    EXPECT_TRUE(std::ranges::equal(residual.values(), expected, identical));
}

TEST_F(ResidualTest, Scales)
{
    const Matrix matrix = assemble(3, {{0, 0, 2.0}, {1, 1, -3.0}, {2, 1, 4.0}, {2, 2, 0.0}});
    const Symmetric symmetric(matrix);
    const Operator a(symmetric);
    Residual residual(3);
    residual.weigh(a);
    std::vector<Real> scales(3);
    const std::vector<Real> b{-1.0, 0.0, 0.0};
    residual.measure(a, b, std::vector<Real>{-5.0, 0.0, 0.0});
    residual.scales(b, scales);
    EXPECT_TRUE(std::ranges::equal(scales, std::vector<Real>{11.0, 35.0, 20.0}, identical));
    const std::vector<Real> zero(3, 0.0);
    residual.measure(a, zero, zero);
    residual.scales(zero, scales);
    EXPECT_TRUE(std::ranges::equal(scales, std::vector<Real>{1.0, 1.0, 1.0}, identical));
}

TEST_F(ResidualTest, Correct)
{
    const auto solver = env_->registry().make<LinearSolver>("lapack", Lookup(env_->options()));
    solver->analyse(matrix_.pattern(), {}, timing_);
    solver->factor(matrix_.values(), timing_);
    Block step(2, 1);
    step.at(0, 0) = 1.0;
    step.at(1, 0) = 0.0;
    solver->solve(Part::All, step, timing_);
    Residual residual(2);
    residual.weigh(a_);
    residual.measure(a_, b_, x_);
    residual.correct(Inverse(*solver), x_, timing_);
    const std::vector<Real> expected{1.0 + step.at(0, 0), 2.0 + step.at(1, 0)};
    EXPECT_TRUE(std::ranges::equal(x_, expected, identical));
}
