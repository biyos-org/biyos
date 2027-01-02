#pragma once

#include "core/env/env.hpp"
#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/options/lookup.hpp"
#include "core/timing/timer.hpp"
#include "linalg/factor/factor.hpp"
#include "linalg/sparse/block.hpp"
#include "linalg/sparse/matrix.hpp"

#include <gtest/gtest.h>

#include <cstdint>
#include <memory>
#include <ostream>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace biyos::test
{

using Build = std::unique_ptr<biyos::Env> (*)();

struct Solver
{
    std::string name;
    Build build;
};

std::vector<Solver> solvers_in(Build build);
std::string solver_name(const testing::TestParamInfo<Solver> &info);
void PrintTo(const Solver &solver, std::ostream *out);

class SolverTest : public testing::TestWithParam<Solver>
{
  protected:
    std::unique_ptr<linalg::LinearSolver> made() const;

    const linalg::Report &factored(linalg::LinearSolver &solver,
                                   const linalg::Matrix &a,
                                   const linalg::Hints &hints = {})
    {
        solver.analyse(a.pattern(), hints, timing_);
        return solver.factor(a.values(), timing_);
    }

    const linalg::Report &refactored(linalg::LinearSolver &solver, const linalg::Matrix &a)
    {
        return solver.factor(a.values(), timing_);
    }

    linalg::Block solved(linalg::LinearSolver &solver, linalg::Part part, linalg::Block b)
    {
        solver.solve(part, b, timing_);
        return b;
    }

    void solved_sparse(linalg::LinearSolver &solver,
                       std::span<const Index> rows,
                       std::span<Real> solution)
    {
        const std::vector<Real> values(rows.size(), 1.0);
        solver.solve_sparse({rows, values}, rows, solution, timing_);
    }

    void expect_close(const linalg::Block &a, const linalg::Block &b) const;
    void expect_solves(linalg::LinearSolver &solver, const linalg::Matrix &a);
    std::int64_t timed(std::string_view name) const;

  private:
    std::unique_ptr<biyos::Env> env_ = GetParam().build();
    TimingTree tree_;
    Timing timing_{env_->stream(), tree_};
    Tolerances tolerances_{Lookup(env_->options())};
};

}
