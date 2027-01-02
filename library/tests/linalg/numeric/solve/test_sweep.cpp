#include "linalg/numeric/solve/sweep.hpp"

#include "core/env/env.hpp"
#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/options/lookup.hpp"
#include "core/timing/timer.hpp"
#include "draws.hpp"
#include "entries.hpp"
#include "graphs.hpp"
#include "harness.hpp"
#include "linalg/dense/tile.hpp"
#include "linalg/factor/factor.hpp"
#include "linalg/factor/multifrontal.hpp"
#include "linalg/kernel/native.hpp"
#include "linalg/numeric/solve/cut.hpp"
#include "linalg/numeric/solve/work.hpp"
#include "linalg/numeric/split.hpp"
#include "linalg/numeric/store.hpp"
#include "linalg/order/natural.hpp"
#include "linalg/pivot/threshold.hpp"
#include "linalg/scale/none.hpp"
#include "linalg/shelves/shelves.hpp"
#include "linalg/sparse/block.hpp"
#include "linalg/sparse/matrix.hpp"
#include "linalg/sparse/permutation.hpp"
#include "linalg/symbolic/analyse.hpp"
#include "linalg/symbolic/assembly.hpp"
#include "linalg/symbolic/forest.hpp"
#include "solutions.hpp"
#include "symbolic/cases.hpp"
#include "symbolic/costs.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <memory>
#include <ranges>
#include <span>
#include <utility>
#include <vector>

namespace
{

using biyos::Env;
using biyos::Index;
using biyos::Lookup;
using biyos::Real;
using biyos::Timing;
using biyos::TimingTree;
using biyos::to_index;
using biyos::to_size;
using biyos::Tolerances;
using biyos::linalg::Block;
using biyos::linalg::Matrix;
using biyos::linalg::Multifrontal;
using biyos::linalg::Native;
using biyos::linalg::Natural;
using biyos::linalg::Pattern;
using biyos::linalg::Permutation;
using biyos::linalg::Report;
using biyos::linalg::Rows;
using biyos::linalg::Threshold;
using biyos::linalg::Tile;
using biyos::linalg::tile_of;
using biyos::linalg::Unscaled;
using biyos::linalg::numeric::Cut;
using biyos::linalg::numeric::kGrain;
using biyos::linalg::numeric::Least;
using biyos::linalg::numeric::Passes;
using biyos::linalg::numeric::Store;
using biyos::linalg::numeric::Sweep;
using biyos::linalg::numeric::Work;
using biyos::linalg::symbolic::analyse;
using biyos::linalg::symbolic::Children;
using biyos::linalg::symbolic::kRoot;
using biyos::linalg::symbolic::parents_of;
using biyos::linalg::symbolic::Settings;
using biyos::linalg::symbolic::Tree;
using biyos::test::amd_of;
using biyos::test::applied;
using biyos::test::assemble;
using biyos::test::bits_of;
using biyos::test::Case;
using biyos::test::cases;
using biyos::test::column_of;
using biyos::test::dyadic;
using biyos::test::Engine;
using biyos::test::Entry;
using biyos::test::grid;
using biyos::test::kSettings;
using biyos::test::kUnmerged;
using biyos::test::natural_of;
using biyos::test::sides;

using Order = std::vector<Index>;

constexpr Least kFine{.part = 1, .tree = 0};
constexpr Passes kAll{.lower = true, .diagonal = true, .upper = true};
constexpr Settings kMerging{.costs = kUnmerged};
constexpr Index kColumns = 3;
constexpr Real kStrong = 4.0;
constexpr Real kWeak = 0x1p-10;
constexpr int kSeed = 5;
constexpr Index kLeaf = 8;
constexpr std::array<Real, 3> kHeld{0x1p60, -0x1p60, 1.0};

Matrix drawn(const Pattern &pattern)
{
    Engine engine(kSeed);
    std::vector<Real> values;
    for (Index j = 0; j < pattern.size(); ++j)
    {
        for (const Index i : pattern.column(j))
        {
            const Real main = j % 2 == 0 ? kWeak : kStrong;
            values.push_back(i == j ? main : dyadic(engine));
        }
    }
    return {pattern, values};
}

Matrix branches()
{
    const Index root = kLeaf * to_index(kHeld.size());
    std::vector<Entry> entries{{root, root, kStrong}};
    for (Index j = 0; j < root; ++j)
    {
        const Index leaf = j - j % kLeaf;
        entries.push_back({root, j, j == leaf ? 1.0 : 0.0});
        for (Index i = j; i < leaf + kLeaf; ++i)
        {
            entries.push_back({i, j, i == j ? 1.0 : 0.0});
        }
    }
    return assemble(root + 1, std::move(entries));
}

struct Problem
{
    Matrix matrix;
    Permutation permutation;
    Least least;
};

class Solver
{
  public:
    explicit Solver(const Problem &problem);

    const Report &report() const noexcept { return report_; }
    const Cut &cut() const noexcept { return cut_; }

    Block solved(Block b, const Passes &passes);
    Block ordered(Block b, const Order &order);
    void spoil();
    Block lowered(Block b) const;
    Block raised(Block b) const;

  private:
    Env env_;
    TimingTree timings_;
    Timing timing_{env_.stream(), timings_};
    Native kernel_;
    Multifrontal factor_;
    Report report_;
    Tree tree_;
    Cut cut_;
    Work work_;
};

Multifrontal::Bricks bricks()
{
    return {.scaling = std::make_unique<Unscaled>(),
            .ordering = std::make_unique<Natural>(),
            .pivoting = std::make_unique<Threshold>(),
            .kernel = std::make_unique<Native>()};
}

Solver::Solver(const Problem &problem)
    : factor_(bricks(),
              kSettings,
              kMerging,
              {.pool = env_.pool(), .count = 1, .grain = kGrain},
              kSeed),
      tree_(analyse(problem.matrix.pattern(), problem.permutation, kMerging, timing_)),
      cut_(tree_.nodes, Children(parents_of(tree_.nodes)), problem.least)
{
    const Matrix &a = problem.matrix;
    factor_.analyse(a.pattern(), {.order = problem.permutation.order()}, timing_);
    report_ = factor_.factor(a.values(), timing_);
    work_.reserve(a.pattern().size(), work_.place(factor_.factors(), cut_), kColumns);
}

Block Solver::solved(Block b, const Passes &passes)
{
    Sweep({.store = factor_.factors(), .cut = cut_}, kernel_, work_)
        .run(tile_of(b), passes, timing_);
    return b;
}

Block Solver::ordered(Block b, const Order &order)
{
    Sweep sweep({.store = factor_.factors(), .cut = cut_}, kernel_, work_);
    for (const Index part : order)
    {
        sweep.forward(part, tile_of(b));
    }
    for (const Index part : order | std::views::reverse)
    {
        sweep.backward(part, tile_of(b), kAll);
    }
    return b;
}

void Solver::spoil()
{
    const Tile<Real> sums = work_.sums(kColumns);
    for (Index c = 0; c < sums.columns(); ++c)
    {
        std::ranges::fill(sums.column(c), 1.0);
    }
}

Block Solver::lowered(Block b) const
{
    const Store &store = factor_.factors();
    for (Index node = 0; node < store.nodes(); ++node)
    {
        const Rows rows = store.rows(node);
        const Tile<const Real> l = store.factor(node);
        for (Index j = 0; j < l.columns(); ++j)
        {
            for (Index i = j + 1; i < l.rows(); ++i)
            {
                b.at(rows[to_size(i)], 0) -= l.at(i, j) * b.at(rows[to_size(j)], 0);
            }
        }
    }
    return b;
}

Block Solver::raised(Block b) const
{
    const Store &store = factor_.factors();
    for (Index node = store.nodes(); node-- > 0;)
    {
        const Rows rows = store.rows(node);
        const Tile<const Real> l = store.factor(node);
        for (Index j = l.columns(); j-- > 0;)
        {
            for (Index i = j + 1; i < l.rows(); ++i)
            {
                b.at(rows[to_size(j)], 0) -= l.at(i, j) * b.at(rows[to_size(i)], 0);
            }
        }
    }
    return b;
}

void visit(const Cut &cut, Index part, Order &order)
{
    for (const Index node : cut.nodes(part) | std::views::reverse)
    {
        for (const Index below : cut.below(node) | std::views::reverse)
        {
            visit(cut, below, order);
        }
    }
    order.push_back(part);
}

Order last_first(const Cut &cut)
{
    Order order;
    for (Index part = cut.parts(); part-- > 0;)
    {
        if (cut.above(part) == kRoot)
        {
            visit(cut, part, order);
        }
    }
    return order;
}

class SweepTest : public testing::Test
{
  protected:
    void expect_close(const Block &have, const Block &want) const
    {
        biyos::test::expect_close(tolerances_, have, want);
    }

    void expect_solved(const Case &item, const Least &least) const
    {
        const Matrix a = drawn(item.pattern);
        Solver solver({.matrix = a, .permutation = item.permutation, .least = least});
        ASSERT_EQ(solver.report().claim, Report::Claim::Exact);
        const Block b = sides(a.pattern().size(), kColumns);
        expect_close(applied(a, solver.solved(b, kAll)), b);
    }

  private:
    Env env_;
    Tolerances tolerances_{Lookup(env_.options())};
};

}

TEST_F(SweepTest, Solved)
{
    for (const Case &item : cases())
    {
        SCOPED_TRACE(item.name);
        expect_solved(item, {});
        expect_solved(item, kFine);
    }
}

TEST_F(SweepTest, Lower)
{
    for (const Case &item : cases())
    {
        SCOPED_TRACE(item.name);
        Solver solver({drawn(item.pattern), item.permutation, kFine});
        const Block b = sides(item.pattern.size(), 1);
        expect_close(solver.solved(b, {.lower = true}), solver.lowered(b));
    }
}

TEST_F(SweepTest, Upper)
{
    for (const Case &item : cases())
    {
        SCOPED_TRACE(item.name);
        Solver solver({drawn(item.pattern), item.permutation, kFine});
        const Block b = sides(item.pattern.size(), 1);
        expect_close(solver.solved(b, {.upper = true}), solver.raised(b));
    }
}

TEST_F(SweepTest, Alone)
{
    for (const Case &item : cases())
    {
        SCOPED_TRACE(item.name);
        Solver solver({drawn(item.pattern), item.permutation, kFine});
        const Block b = sides(item.pattern.size(), kColumns);
        const Block whole = solver.solved(b, kAll);
        const Block lower = solver.solved(b, {.lower = true});
        const Block middle = solver.solved(lower, {.diagonal = true});
        EXPECT_EQ(bits_of(solver.solved(middle, {.upper = true})), bits_of(whole));
        const Passes rest{.diagonal = true, .upper = true};
        EXPECT_EQ(bits_of(solver.solved(lower, rest)), bits_of(whole));
    }
}

TEST_F(SweepTest, Columns)
{
    for (const Case &item : cases())
    {
        SCOPED_TRACE(item.name);
        Solver solver({drawn(item.pattern), item.permutation, kFine});
        const Block b = sides(item.pattern.size(), kColumns);
        const Block whole = solver.solved(b, kAll);
        for (Index c = 0; c < kColumns; ++c)
        {
            const Block x = solver.solved(column_of(b, c), kAll);
            EXPECT_EQ(bits_of(x), bits_of(column_of(whole, c)));
        }
    }
}

TEST_F(SweepTest, Ordered)
{
    Index moved = 0;
    for (const Case &item : cases())
    {
        SCOPED_TRACE(item.name);
        Solver solver({drawn(item.pattern), item.permutation, kFine});
        const Block b = sides(item.pattern.size(), kColumns);
        const Order order = last_first(solver.cut());
        EXPECT_EQ(bits_of(solver.ordered(b, order)), bits_of(solver.solved(b, kAll)));
        moved += std::ranges::is_sorted(order) ? 0 : 1;
    }
    EXPECT_GT(moved, 10);
}

TEST_F(SweepTest, Received)
{
    const Matrix a = branches();
    const Index root = a.pattern().size() - 1;
    Solver solver({a, natural_of(root + 1), kFine});
    ASSERT_EQ(to_size(solver.cut().parts()), kHeld.size() + 1);
    Block b(root + 1, 1);
    for (std::size_t leaf = 0; leaf < kHeld.size(); ++leaf)
    {
        b.at(kLeaf * to_index(leaf), 0) = -kHeld[leaf];
    }
    EXPECT_EQ(solver.solved(b, {.lower = true}).at(root, 0), 1.0);
}

TEST_F(SweepTest, Spoiled)
{
    const Pattern pattern = grid(6);
    Solver solver({drawn(pattern), amd_of(pattern), kFine});
    const Block b = sides(pattern.size(), kColumns);
    const Block whole = solver.solved(b, kAll);
    solver.spoil();
    EXPECT_EQ(bits_of(solver.solved(b, kAll)), bits_of(whole));
}

TEST_F(SweepTest, Delayed)
{
    const Pattern pattern = grid(12);
    const Matrix a = drawn(pattern);
    Solver solver({a, amd_of(pattern), kFine});
    EXPECT_GT(solver.report().delayed, 20);
    EXPECT_GT(solver.cut().parts(), 5);
    const Block b = sides(pattern.size(), 1);
    expect_close(applied(a, solver.solved(b, kAll)), b);
}
