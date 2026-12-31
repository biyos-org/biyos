#include "linalg/residual/judge.hpp"

#include "core/numbers.hpp"
#include "entries.hpp"
#include "linalg/residual/backward.hpp"
#include "linalg/residual/operator.hpp"
#include "linalg/residual/residual.hpp"
#include "linalg/residual/symmetric.hpp"
#include "linalg/sparse/matrix.hpp"

#include <gtest/gtest.h>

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

class JudgeTest : public testing::Test
{
  protected:
    void aim(Real target)
    {
        residual_.weigh(a_);
        residual_.measure(a_, b_, {{0.0, 0.0, 0.0}});
        judge_.reserve(3);
        judge_.aim(residual_, b_, {.floor = none_, .share = none_}, target);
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
