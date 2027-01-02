#pragma once

#include "core/env/env.hpp"
#include "core/numbers.hpp"
#include "core/options/lookup.hpp"
#include "core/options/options.hpp"
#include "core/timing/deadline.hpp"
#include "core/timing/timer.hpp"
#include "ipm/engine.hpp"
#include "ipm/form/form.hpp"
#include "ipm/outcome.hpp"
#include "ipm/solve.hpp"
#include "quadratic.hpp"
#include "solver/bricks.hpp"

#include <gtest/gtest.h>

#include <span>
#include <vector>

namespace biyos::test
{

class Solving : public testing::Test
{
  protected:
    void SetUp() override { solver::add_bricks(env.registry(), env.pool()); }

    ipm::Form form_of(Quadratic &problem) { return ipm::Form::build(problem, lookup, timing); }

    ipm::Outcome solve(ipm::Form &form, Stopping preset, ipm::Exit *referee = nullptr)
    {
        const std::vector<Real> start(form.original().variables.own.size(), 1.0);
        return solve(form, start, preset, referee);
    }

    ipm::Outcome solve(ipm::Form &form,
                       std::span<const Real> start,
                       Stopping preset,
                       ipm::Exit *referee = nullptr)
    {
        const Deadline deadline(lookup, env.clock(), env.interrupt());
        return ipm::solve(form,
                          {.start = start},
                          env.registry(),
                          lookup,
                          preset,
                          deadline,
                          timing,
                          referee);
    }

    ipm::Outcome solve(Quadratic &problem, Stopping preset, ipm::Exit *referee = nullptr)
    {
        ipm::Form form = form_of(problem);
        return solve(form, preset, referee);
    }

    Env env;
    Options options{env};
    Lookup lookup{options};
    TimingTree tree;
    Timing timing{env.stream(), tree};
};

}
