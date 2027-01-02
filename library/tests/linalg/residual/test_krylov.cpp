#include "linalg/residual/krylov.hpp"

#include "core/env/env.hpp"
#include "core/numbers.hpp"
#include "core/numeric/identical.hpp"
#include "core/timing/timer.hpp"
#include "entries.hpp"
#include "environment.hpp"
#include "linalg/residual/inverse.hpp"
#include "linalg/residual/judge.hpp"
#include "linalg/residual/operator.hpp"
#include "linalg/residual/residual.hpp"
#include "linalg/residual/symmetric.hpp"
#include "linalg/sparse/block.hpp"
#include "linalg/sparse/matrix.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <memory>
#include <numeric>
#include <vector>

namespace
{

using biyos::Env;
using biyos::identical;
using biyos::Index;
using biyos::Real;
using biyos::Timing;
using biyos::TimingTree;
using biyos::to_size;
using biyos::linalg::Block;
using biyos::linalg::Inverse;
using biyos::linalg::Judge;
using biyos::linalg::Krylov;
using biyos::linalg::Matrix;
using biyos::linalg::Operator;
using biyos::linalg::Residual;
using biyos::linalg::Symmetric;
using biyos::test::assemble;
using biyos::test::Entry;
using biyos::test::linalg_env;

constexpr Real kTarget = 1e-12;

std::vector<Real> ladder(Index size)
{
    std::vector<Real> steps(to_size(size));
    std::iota(steps.begin(), steps.end(), 1.0);
    return steps;
}

struct Plain
{
    void solve(Block &, Timing) {}
};

class KrylovTest : public testing::Test
{
  protected:
    void aim(const std::vector<Real> &diagonal, Real leeway)
    {
        size_ = static_cast<Index>(diagonal.size());
        std::vector<Entry> entries;
        for (Index k = 0; k < size_; ++k)
        {
            entries.push_back({k, k, diagonal[to_size(k)]});
        }
        matrix_ = assemble(size_, entries);
        b_.assign(diagonal.size(), 1.0);
        leeway_.assign(diagonal.size(), leeway);
        krylov_.reserve(size_, size_);
        residual_ = Residual(size_);
        residual_.weigh(Operator(Symmetric(matrix_)));
    }

    Index run(Index steps)
    {
        const Symmetric symmetric(matrix_);
        const Operator a(symmetric);
        std::vector<Real> x(b_.size(), 0.0);
        residual_.measure(a, b_, x);
        judge_.reserve(size_);
        judge_.aim(residual_, b_, {.floor = leeway_, .share = leeway_}, kTarget);
        const Index taken =
            krylov_.run({a, Inverse(plain_), residual_.values(), judge_}, steps, x, timing_);
        residual_.measure(a, b_, x);
        return taken;
    }

    bool accepted() const { return judge_.accepts(residual_.values()); }

    void expect_first()
    {
        const Index taken = run(size_);
        EXPECT_LT(taken, size_);
        EXPECT_TRUE(accepted());
        for (Index steps = 1; steps < taken; ++steps)
        {
            EXPECT_EQ(run(steps), steps);
            EXPECT_FALSE(accepted());
        }
    }

    std::unique_ptr<Env> env_ = linalg_env();
    TimingTree tree_;
    Timing timing_{env_->stream(), tree_};
    Matrix matrix_ = assemble(0, {});
    Index size_ = 0;
    std::vector<Real> leeway_;
    std::vector<Real> b_;
    Plain plain_;
    Residual residual_{0};
    Judge judge_;
    Krylov krylov_;
};

}

TEST_F(KrylovTest, First)
{
    aim(ladder(10), 0.3);
    expect_first();
}

TEST_F(KrylovTest, Graded)
{
    aim(ladder(40), 1e-2);
    for (std::size_t row = 0; row < leeway_.size(); row += 3)
    {
        leeway_[row] = 1e-4;
    }
    expect_first();
}

TEST_F(KrylovTest, Renewed)
{
    aim(ladder(10), 0.3);
    const Index fresh = run(size_);
    const std::vector<Real> left(residual_.values().begin(), residual_.values().end());
    aim(ladder(40), 1e-2);
    run(size_);
    aim(ladder(10), 0.3);
    EXPECT_EQ(run(size_), fresh);
    EXPECT_TRUE(std::ranges::equal(residual_.values(), left, identical));
}

TEST_F(KrylovTest, Started)
{
    aim(ladder(40), 2.0);
    const Index taken = run(40);
    EXPECT_EQ(taken, 0);
}
