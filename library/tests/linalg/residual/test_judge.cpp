#include "linalg/residual/judge.hpp"

#include "core/numbers.hpp"
#include "entries.hpp"
#include "linalg/residual/backward.hpp"
#include "linalg/residual/operator.hpp"
#include "linalg/residual/residual.hpp"
#include "linalg/residual/symmetric.hpp"
#include "linalg/sparse/matrix.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <functional>
#include <limits>
#include <vector>

namespace
{

using biyos::Real;
using biyos::linalg::Judge;
using biyos::linalg::Matrix;
using biyos::linalg::Operator;
using biyos::linalg::Residual;
using biyos::linalg::Symmetric;
using biyos::test::assemble;

constexpr Real kTarget = 1e-10;
constexpr Real kGap = 1e-6;
constexpr Real kFar = 1e10;
constexpr Real kNan = std::numeric_limits<Real>::quiet_NaN();

class JudgeTest : public testing::Test
{
  protected:
    void aim(Real target) { aim(target, none_); }

    void aim(Real target, const std::vector<Real> &share)
    {
        residual_.weigh(a_);
        residual_.measure(a_, b_, {{0.0, 0.0, 0.0}});
        judge_.reserve(3);
        judge_.aim(residual_, b_, {.floor = none_, .share = share}, target);
    }

    bool accepted_at(const std::vector<Real> &lengths)
    {
        std::vector<Real> residual(3);
        std::ranges::transform(lengths, judge_.units(), residual.begin(), std::multiplies());
        return judge_.accepts(residual);
    }

    Judge::Verdict verdict(const std::vector<Real> &x)
    {
        const auto backward = residual_.measure(a_, b_, x);
        return judge_.verdict(backward, residual_.values());
    }

    Matrix matrix_ = assemble(3, {{0, 0, 1.0}, {1, 0, 1.0}, {2, 0, 2.0}, {1, 1, 0.0}, {2, 2, 0.0}});
    Symmetric symmetric_{matrix_};
    Operator a_{symmetric_};
    Residual residual_{3};
    Judge judge_;
    std::vector<Real> b_{0.0, 0.0, kGap};
    std::vector<Real> none_{0.0, 0.0, 0.0};
};

}

TEST_F(JudgeTest, Grown)
{
    aim(kTarget);
    EXPECT_FALSE(verdict({0.0, 0.0, 0.0}).accepted);
    const Judge::Verdict grown = verdict({0.0, 2.0 * kFar, -kFar});
    EXPECT_LE(grown.backward.worst(), kTarget);
    EXPECT_FALSE(grown.accepted);
}

TEST_F(JudgeTest, Target)
{
    const std::vector<Real> close{0.5 * kGap * (1.0 - 1e-4), -0.5 * kGap, 0.0};
    b_ = {0.0, 0.5 * kGap, kGap};
    aim(kTarget);
    EXPECT_FALSE(verdict(close).accepted);
    aim(1e-3);
    EXPECT_TRUE(verdict(close).accepted);
}

TEST_F(JudgeTest, Unit)
{
    const std::vector<std::vector<Real>> shares{none_,
                                                {1e-3, 0.0, 0.0},
                                                {1e-3, 1e-9, 0.0},
                                                {1e-3, 1e-9, 2.0}};
    for (const std::vector<Real> &share : shares)
    {
        aim(kTarget, share);
        EXPECT_TRUE(accepted_at({0.999, 0.0, 0.0}));
        EXPECT_TRUE(accepted_at({0.0, 0.6, -0.79}));
        EXPECT_TRUE(accepted_at({-0.57, 0.57, 0.57}));
        EXPECT_FALSE(accepted_at({2.0, 2.0, 2.0}));
    }
}

TEST_F(JudgeTest, NotFinite)
{
    aim(kTarget, {1e-3, 0.0, 0.0});
    EXPECT_FALSE(judge_.accepts(std::vector<Real>{kNan, 0.0, 0.0}));
    EXPECT_FALSE(judge_.accepts(std::vector<Real>{0.0, kNan, 0.0}));
}
