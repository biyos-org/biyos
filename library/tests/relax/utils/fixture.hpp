#pragma once

#include "core/env/env.hpp"
#include "core/options/lookup.hpp"
#include "core/timing/timer.hpp"
#include "environment.hpp"
#include "linalg/factor/factor.hpp"

#include <gtest/gtest.h>

#include <cstdint>
#include <memory>

namespace biyos::test
{

class SolverFixture : public testing::Test
{
  protected:
    Timing timing() { return {env_->stream(), tree_}; }
    linalg::LinearSolver &solver() noexcept { return *solver_; }

    std::int64_t factors() const
    {
        std::int64_t total = 0;
        for (const auto &node : tree_.nodes())
        {
            total += node.name == "factor" ? node.count : 0;
        }
        return total;
    }

    std::unique_ptr<Env> env_ = linalg_env();
    Lookup lookup_{env_->options()};
    TimingTree tree_;

  private:
    std::unique_ptr<linalg::LinearSolver> solver_ =
        env_->registry().select<linalg::LinearSolver>(lookup_);
};

}
