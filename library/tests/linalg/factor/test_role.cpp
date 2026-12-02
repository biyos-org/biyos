#include "linalg/factor/factor.hpp"

#include "core/env/env.hpp"
#include "core/env/error.hpp"
#include "core/numbers.hpp"
#include "core/timing/timer.hpp"
#include "linalg/dense/tile.hpp"
#include "linalg/sparse/block.hpp"
#include "linalg/sparse/pattern.hpp"
#include "refusal.hpp"

#include <gtest/gtest.h>

#include <cstdint>
#include <limits>
#include <numeric>
#include <span>
#include <string_view>
#include <vector>

namespace
{

using biyos::Env;
using biyos::Error;
using biyos::ErrorKind;
using biyos::Index;
using biyos::Offset;
using biyos::Real;
using biyos::Timing;
using biyos::TimingTree;
using biyos::to_index;
using biyos::to_size;
using biyos::linalg::Block;
using biyos::linalg::Hints;
using biyos::linalg::Inertia;
using biyos::linalg::LinearSolver;
using biyos::linalg::Part;
using biyos::linalg::Pattern;
using biyos::linalg::Report;
using biyos::linalg::Side;
using biyos::linalg::Tile;
using biyos::test::failure;
using biyos::test::refusal;

constexpr Index kSize = 3;
constexpr Index kPanel = LinearSolver::kPanel;

using Capabilities = LinearSolver::Capabilities;

Capabilities partial()
{
    Capabilities capabilities{};
    capabilities.partial = true;
    return capabilities;
}

Capabilities sparse_side()
{
    Capabilities capabilities = partial();
    capabilities.sparse_side = true;
    return capabilities;
}

class Recorder : public LinearSolver
{
  public:
    explicit Recorder(Capabilities offered = partial()) : offered_(offered) {}

    Capabilities capabilities() const noexcept override { return offered_; }

    std::vector<Index> widths;
    std::vector<Part> parts;
    std::vector<Index> zeros;
    Report::Claim claim = Report::Claim::Exact;
    Index analysed = 0;
    Index factored = 0;
    bool fails = false;
    bool refuses = false;
    bool fills = false;
    bool measures = true;
    bool improves = false;

  private:
    void do_analyse(const Pattern &pattern, const Hints &, Report &report, Timing) override
    {
        ++analysed;
        if (refuses)
        {
            throw Error(ErrorKind::Brick, "recorder", "refused");
        }
        report.statistics.entries = measures ? pattern.entries() : report.statistics.entries;
    }

    void do_factor(std::span<const Real>, Report &report, Timing) override
    {
        ++factored;
        if (fails)
        {
            throw Error(ErrorKind::Brick, "recorder", "failed");
        }
        for (const Index zero : zeros)
        {
            report.zeros.push_back(zero);
        }
        report.inertia.zero = to_index(zeros.size());
        if (fills)
        {
            report.inertia.positive = 1;
            report.inertia.negative = 1;
            report.perturbed = 1;
            report.delayed = 1;
            report.rank = 2;
        }
        report.claim = claim;
    }

    void do_solve(Part part, Tile<Real> panel, Timing) override
    {
        parts.push_back(part);
        widths.push_back(panel.columns());
        for (Index j = 0; j < panel.columns(); ++j)
        {
            for (Index i = 0; i < panel.rows(); ++i)
            {
                panel.at(i, j) += 1.0;
            }
        }
    }

    bool do_improve() override { return improves; }

    Capabilities offered_;
};

class Sparse : public Recorder
{
  public:
    Sparse() : Recorder(sparse_side()) {}

    std::vector<Index> rows;
    std::vector<Index> wanted;

  private:
    void do_sparse(const Side &side,
                   std::span<const Index> components,
                   std::span<Real> solution,
                   Timing) override
    {
        rows.assign(side.rows.begin(), side.rows.end());
        wanted.assign(components.begin(), components.end());
        for (Real &value : solution)
        {
            value = 2.0;
        }
    }
};

Pattern diagonal(Index n)
{
    std::vector<Offset> starts(to_size(n) + 1);
    std::iota(starts.begin(), starts.end(), Offset{0});
    std::vector<Index> rows(to_size(n));
    std::iota(rows.begin(), rows.end(), 0);
    return Pattern(n, std::move(starts), std::move(rows));
}

std::vector<Real> ones(Index n)
{
    return std::vector<Real>(to_size(n), 1.0);
}

bool all_equal(const Block &block, Real value)
{
    for (const Real entry : block.values())
    {
        if (entry != value)
        {
            return false;
        }
    }
    return true;
}

class RoleTest : public testing::Test
{
  protected:
    void analyse(LinearSolver &solver, const Hints &hints = {})
    {
        solver.analyse(diagonal(kSize), hints, timing_);
    }

    const Report &factor(LinearSolver &solver, std::span<const Real> values)
    {
        return solver.factor(values, timing_);
    }

    const Report &factored(LinearSolver &solver)
    {
        analyse(solver);
        return factor(solver, ones(kSize));
    }

    void solve(LinearSolver &solver, Part part, Block &block)
    {
        solver.solve(part, block, timing_);
    }

    void solve_sparse(LinearSolver &solver,
                      const Side &side,
                      std::span<const Index> wanted,
                      std::span<Real> solution)
    {
        solver.solve_sparse(side, wanted, solution, timing_);
    }

    std::int64_t timed(std::string_view name) const;

  private:
    Env env_;
    TimingTree tree_;
    Timing timing_{env_.stream(), tree_};
};

std::int64_t RoleTest::timed(std::string_view name) const
{
    std::int64_t count = 0;
    for (const TimingTree::Node &node : tree_.nodes())
    {
        count += node.name == name ? node.count : 0;
    }
    return count;
}

}

TEST_F(RoleTest, Panels)
{
    Recorder solver;
    factored(solver);
    Block block(kSize, 2 * kPanel + 5);
    solve(solver, Part::All, block);
    EXPECT_EQ(solver.widths, (std::vector<Index>{kPanel, kPanel, 5}));
    EXPECT_TRUE(all_equal(block, 1.0));
    solver.widths.clear();
    Block exact(kSize, kPanel);
    solve(solver, Part::All, exact);
    EXPECT_EQ(solver.widths, (std::vector<Index>{kPanel}));
    solver.widths.clear();
    Block none(kSize, 0);
    solve(solver, Part::All, none);
    EXPECT_TRUE(solver.widths.empty());
}

TEST_F(RoleTest, Parts)
{
    Recorder solver;
    factored(solver);
    Block block(kSize, 1);
    for (const Part part :
         {Part::All, Part::Lower, Part::Diagonal, Part::Upper, Part::DiagonalUpper})
    {
        solve(solver, part, block);
    }
    EXPECT_EQ(solver.parts,
              (std::vector<Part>{Part::All,
                                 Part::Lower,
                                 Part::Diagonal,
                                 Part::Upper,
                                 Part::DiagonalUpper}));
}

TEST_F(RoleTest, Zeros)
{
    Recorder solver;
    solver.zeros = {1, 2};
    const Report &report = factored(solver);
    EXPECT_EQ(report.zeros, (std::vector<Index>{1, 2}));
    Block block(kSize, 1);
    const std::string blocked = "invalid argument: solve: factor has 2 zero pivots";
    EXPECT_EQ(refusal([&] { solve(solver, Part::All, block); }), blocked);
    EXPECT_EQ(refusal([&] { solve(solver, Part::Diagonal, block); }), blocked);
    EXPECT_EQ(refusal([&] { solve(solver, Part::DiagonalUpper, block); }), blocked);
    solve(solver, Part::Lower, block);
    solve(solver, Part::Upper, block);
    EXPECT_EQ(solver.parts, (std::vector<Part>{Part::Lower, Part::Upper}));
}

TEST_F(RoleTest, Unclaimed)
{
    Sparse solver;
    solver.claim = Report::Claim::None;
    factored(solver);
    Block block(kSize, 1);
    const std::string blocked = "invalid argument: solve: factor claims nothing";
    for (const Part part :
         {Part::All, Part::Lower, Part::Diagonal, Part::Upper, Part::DiagonalUpper})
    {
        EXPECT_EQ(refusal([&] { solve(solver, part, block); }), blocked);
    }
    const std::vector<Index> rows{0};
    const std::vector<Real> values{1.0};
    std::vector<Real> solution(1);
    EXPECT_EQ(refusal([&] { solve_sparse(solver, {rows, values}, rows, solution); }), blocked);
    EXPECT_TRUE(solver.parts.empty());
    EXPECT_TRUE(solver.rows.empty());
    solver.claim = Report::Claim::Perturbed;
    factor(solver, ones(kSize));
    solve(solver, Part::Lower, block);
    EXPECT_EQ(solver.parts, (std::vector<Part>{Part::Lower}));
}

TEST_F(RoleTest, Reset)
{
    Recorder solver;
    solver.zeros = {1};
    analyse(solver);
    const Report &report = factor(solver, ones(kSize));
    const Index *zeros = report.zeros.data();
    EXPECT_GE(report.zeros.capacity(), to_size(kSize));
    EXPECT_EQ(report.statistics.entries, Offset{kSize});
    solver.zeros = {};
    solver.claim = Report::Claim::Perturbed;
    factor(solver, ones(kSize));
    EXPECT_TRUE(report.zeros.empty());
    EXPECT_EQ(report.claim, Report::Claim::Perturbed);
    EXPECT_EQ(report.statistics.entries, Offset{kSize});
    solver.zeros = {2, 1, 0};
    factor(solver, ones(kSize));
    EXPECT_EQ(report.zeros.data(), zeros);
    EXPECT_EQ(solver.analysed, 1);
    EXPECT_EQ(solver.factored, 3);
}

TEST_F(RoleTest, Cleared)
{
    Recorder solver;
    solver.fills = true;
    solver.claim = Report::Claim::Perturbed;
    const Report &report = factored(solver);
    EXPECT_EQ(report.rank, 2);
    solver.fills = false;
    factor(solver, ones(kSize));
    EXPECT_EQ(report.inertia, (Inertia{.positive = 0, .negative = 0, .zero = 0}));
    EXPECT_EQ(report.perturbed, 0);
    EXPECT_EQ(report.delayed, 0);
    EXPECT_EQ(report.rank, 0);
    solver.fills = true;
    solver.zeros = {1};
    factor(solver, ones(kSize));
    solver.measures = false;
    analyse(solver);
    EXPECT_EQ(report.statistics.entries, Offset{0});
    EXPECT_EQ(report.rank, 0);
    EXPECT_TRUE(report.zeros.empty());
    EXPECT_EQ(report.claim, Report::Claim::None);
}

TEST_F(RoleTest, Settled)
{
    Recorder solver;
    solver.zeros = {2, 0};
    solver.fills = true;
    solver.claim = Report::Claim::Perturbed;
    const Report &report = factored(solver);
    EXPECT_EQ(report.zeros, (std::vector<Index>{0, 2}));
    EXPECT_EQ(report.inertia, (Inertia{.positive = 0, .negative = 0, .zero = 2}));
    solver.claim = Report::Claim::Exact;
    EXPECT_EQ(failure([&] { factor(solver, ones(kSize)); }, ErrorKind::Brick),
              "brick: factor: reported 1 perturbed pivots with an exact claim");
    Block block(kSize, 1);
    EXPECT_EQ(refusal([&] { solve(solver, Part::Lower, block); }),
              "invalid argument: solve: has no factor");
}

TEST_F(RoleTest, Failed)
{
    Recorder solver;
    const Report &report = factored(solver);
    solver.fails = true;
    solver.zeros = {1};
    EXPECT_EQ(failure([&] { factor(solver, ones(kSize)); }, ErrorKind::Brick),
              "brick: recorder: failed");
    EXPECT_EQ(report.claim, Report::Claim::None);
    Block block(kSize, 1);
    EXPECT_EQ(refusal([&] { solve(solver, Part::Lower, block); }),
              "invalid argument: solve: has no factor");
    solver.fails = false;
    factor(solver, ones(kSize));
    solver.refuses = true;
    EXPECT_EQ(failure([&] { analyse(solver); }, ErrorKind::Brick), "brick: recorder: refused");
    EXPECT_EQ(refusal([&] { factor(solver, ones(kSize)); }),
              "invalid argument: factor: has no analysis");
    EXPECT_EQ(refusal([&] { solve(solver, Part::Lower, block); }),
              "invalid argument: solve: has no factor");
}

TEST_F(RoleTest, State)
{
    Recorder solver;
    EXPECT_EQ(refusal([&] { factor(solver, ones(kSize)); }),
              "invalid argument: factor: has no analysis");
    Block block(kSize, 1);
    EXPECT_EQ(refusal([&] { solve(solver, Part::All, block); }),
              "invalid argument: solve: has no factor");
    analyse(solver);
    EXPECT_EQ(refusal([&] { solve(solver, Part::All, block); }),
              "invalid argument: solve: has no factor");
    factor(solver, ones(kSize));
    solve(solver, Part::All, block);
    analyse(solver);
    EXPECT_EQ(refusal([&] { solve(solver, Part::All, block); }),
              "invalid argument: solve: has no factor");
    const std::vector<std::int8_t> wrong(2, 1);
    EXPECT_EQ(refusal([&] { analyse(solver, {.signs = wrong}); }),
              "invalid argument: signs: 2 for size 3");
    factor(solver, ones(kSize));
    EXPECT_EQ(solver.analysed, 2);
}

TEST_F(RoleTest, Values)
{
    Recorder solver;
    analyse(solver);
    EXPECT_EQ(refusal([&] { factor(solver, ones(2)); }),
              "invalid argument: values: 2 for 3 entries");
    std::vector<Real> values = ones(kSize);
    values[1] = std::numeric_limits<Real>::infinity();
    EXPECT_EQ(refusal([&] { factor(solver, values); }), "invalid argument: value 1: is not finite");
    values[1] = std::numeric_limits<Real>::quiet_NaN();
    EXPECT_EQ(refusal([&] { factor(solver, values); }), "invalid argument: value 1: is not finite");
    EXPECT_EQ(solver.factored, 0);
}

TEST_F(RoleTest, Rows)
{
    Recorder solver;
    factored(solver);
    Block block(kSize + 1, 1);
    EXPECT_EQ(refusal([&] { solve(solver, Part::Lower, block); }),
              "invalid argument: solve: right side of 4 rows against 3 columns");
    EXPECT_TRUE(solver.parts.empty());
}

TEST_F(RoleTest, Hints)
{
    Recorder solver;
    const std::vector<std::int8_t> signs{1, -1, 1};
    const std::vector<Index> pairs{1, 0, -1};
    const std::vector<Index> order{2, 0, 1};
    const std::vector<Real> scale{1.0, 0.5, 4.0};
    analyse(solver, {.signs = signs, .pairs = pairs, .order = order, .scale = scale});
    EXPECT_EQ(solver.analysed, 1);
    const std::vector<std::int8_t> zero{1, 0, 1};
    EXPECT_EQ(refusal([&] { analyse(solver, {.signs = zero}); }),
              "invalid argument: sign of 1: is 0, not 1 or -1");
    const std::vector<std::int8_t> two{1, 1, 2};
    EXPECT_EQ(refusal([&] { analyse(solver, {.signs = two}); }),
              "invalid argument: sign of 2: is 2, not 1 or -1");
    const std::vector<Index> itself{0, -1, -1};
    EXPECT_EQ(refusal([&] { analyse(solver, {.pairs = itself}); }),
              "invalid argument: pair of 0: is itself");
    const std::vector<Index> short_order{0, 1};
    EXPECT_EQ(refusal([&] { analyse(solver, {.order = short_order}); }),
              "invalid argument: order: 2 for size 3");
    const std::vector<Index> repeated{0, 0, 1};
    EXPECT_EQ(refusal([&] { analyse(solver, {.order = repeated}); }),
              "invalid argument: position 1: repeated index 0");
    const std::vector<Real> short_scale{1.0};
    EXPECT_EQ(refusal([&] { analyse(solver, {.scale = short_scale}); }),
              "invalid argument: scale: 1 for size 3");
    EXPECT_EQ(solver.analysed, 1);
}

TEST_F(RoleTest, Scale)
{
    Recorder solver;
    const Real infinity = std::numeric_limits<Real>::infinity();
    for (const Real bad : {0.0, -1.0, infinity, std::numeric_limits<Real>::quiet_NaN()})
    {
        const std::vector<Real> scale{1.0, 1.0, bad};
        const std::string reason = refusal([&] { analyse(solver, {.scale = scale}); });
        EXPECT_EQ(reason.rfind("invalid argument: scale of 2: ", 0), 0U) << reason;
        EXPECT_NE(reason.find("is not positive and finite"), std::string::npos) << reason;
    }
    EXPECT_EQ(refusal([&] { analyse(solver, {.scale = std::vector<Real>{1.0, -0.0, 1.0}}); }),
              "invalid argument: scale of 1: -0 is not positive and finite");
    EXPECT_EQ(solver.analysed, 0);
}

TEST_F(RoleTest, Refused)
{
    Recorder solver;
    factored(solver);
    const std::vector<Index> rows{0};
    const std::vector<Real> values{1.0};
    std::vector<Real> solution(1);
    EXPECT_EQ(failure([&] { solve_sparse(solver, {rows, values}, rows, solution); },
                      ErrorKind::Unsupported),
              "unsupported: solve: sparse right side needs sparse_side");
    Recorder fresh;
    EXPECT_EQ(failure([&] { solve_sparse(fresh, {rows, values}, rows, solution); },
                      ErrorKind::Unsupported),
              "unsupported: solve: sparse right side needs sparse_side");
}

TEST_F(RoleTest, Whole)
{
    Recorder solver(Capabilities{});
    factored(solver);
    Block block(kSize, 1);
    for (const Part part : {Part::Lower, Part::Diagonal, Part::Upper, Part::DiagonalUpper})
    {
        EXPECT_EQ(failure([&] { solve(solver, part, block); }, ErrorKind::Unsupported),
                  "unsupported: solve: partial solve needs partial");
    }
    solve(solver, Part::All, block);
    EXPECT_EQ(solver.parts, (std::vector<Part>{Part::All}));
}

TEST_F(RoleTest, Sparse)
{
    Sparse solver;
    const std::vector<Index> rows{0, 2};
    const std::vector<Real> values{1.0, 3.0};
    const std::vector<Index> wanted{1};
    std::vector<Real> solution(1);
    EXPECT_EQ(refusal([&] { solve_sparse(solver, {rows, values}, wanted, solution); }),
              "invalid argument: solve: has no factor");
    factored(solver);
    solve_sparse(solver, {rows, values}, wanted, solution);
    EXPECT_EQ(solver.rows, rows);
    EXPECT_EQ(solver.wanted, wanted);
    EXPECT_EQ(solution, (std::vector<Real>{2.0}));
    EXPECT_EQ(
        refusal([&] { solve_sparse(solver, {rows, std::vector<Real>{1.0}}, wanted, solution); }),
        "invalid argument: side: 1 values for 2 rows");
    std::vector<Real> wide(2);
    EXPECT_EQ(refusal([&] { solve_sparse(solver, {rows, values}, wanted, wide); }),
              "invalid argument: solution: 2 values for 1 components");
    const std::vector<Index> outside{0, 3};
    EXPECT_EQ(refusal([&] { solve_sparse(solver, {outside, values}, wanted, solution); }),
              "invalid argument: side row 1: index 3 out of range");
    const std::vector<Index> negative{-1};
    EXPECT_EQ(refusal([&] { solve_sparse(solver, {rows, values}, negative, solution); }),
              "invalid argument: component 0: index -1 out of range");
}

TEST_F(RoleTest, Unprovided)
{
    Recorder solver(sparse_side());
    factored(solver);
    const std::vector<Index> rows{0};
    const std::vector<Real> values{1.0};
    std::vector<Real> solution(1);
    EXPECT_EQ(
        failure([&] { solve_sparse(solver, {rows, values}, rows, solution); }, ErrorKind::Internal),
        "internal error: solve: sparse_side is claimed but not provided");
}

TEST_F(RoleTest, Improve)
{
    Recorder solver;
    EXPECT_FALSE(solver.improve());
    solver.improves = true;
    EXPECT_TRUE(solver.improve());
}

TEST_F(RoleTest, Timed)
{
    Sparse solver;
    factored(solver);
    Block block(kSize, 1);
    solve(solver, Part::All, block);
    const std::vector<Index> rows{0};
    const std::vector<Real> values{1.0};
    std::vector<Real> solution(1);
    solve_sparse(solver, {rows, values}, rows, solution);
    EXPECT_EQ(timed("analyse"), 1);
    EXPECT_EQ(timed("factor"), 1);
    EXPECT_EQ(timed("solve"), 2);
}
