#include "basis.hpp"
#include "core/basis/status.hpp"
#include "core/numbers.hpp"
#include "core/numeric/identical.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/options/lookup.hpp"
#include "core/options/options.hpp"
#include "core/timing/timer.hpp"
#include "corner.hpp"
#include "draft.hpp"
#include "draws.hpp"
#include "linalg/lu/lu.hpp"
#include "lines.hpp"
#include "model/model.hpp"
#include "presolve/duals.hpp"
#include "presolve/engine.hpp"
#include "presolve/matrix.hpp"
#include "presolve/reduction.hpp"
#include "program.hpp"
#include "registered.hpp"
#include "sides.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <span>
#include <type_traits>
#include <utility>
#include <vector>

namespace
{

using biyos::identical;
using biyos::Index;
using biyos::Lookup;
using biyos::Model;
using biyos::Option;
using biyos::Real;
using biyos::Timing;
using biyos::TimingTree;
using biyos::to_index;
using biyos::to_size;
using biyos::Tolerances;
using biyos::basis::Status;
using biyos::linalg::Deficiency;
using biyos::linalg::Lu;
using biyos::presolve::Engine;
using biyos::presolve::Multipliers;
using biyos::presolve::Pass;
using biyos::presolve::Range;
using biyos::presolve::Reduction;
using biyos::presolve::Stage;
using biyos::presolve::Step;
using biyos::test::Basis;
using biyos::test::below;
using biyos::test::column;
using biyos::test::Corner;
using biyos::test::Draft;
using biyos::test::holds;
using biyos::test::Mask;
using biyos::test::members_of;
using biyos::test::model_of;
using biyos::test::Optimum;
using biyos::test::Program;
using biyos::test::random_draft;
using biyos::test::row;
using biyos::test::Sides;
using biyos::test::sides_of;
using biyos::test::slack_corner;
using biyos::test::term;

constexpr Index kDrafts = 2000;
constexpr Real kNear = 1e-9;
constexpr Real kThreshold = 0.1;
constexpr std::size_t kBricks = 4;

static_assert(std::is_trivially_copyable_v<Step>);

const std::array kMergeFirst{
    Stage{.brick = "duplicate", .option = Option::PresolveDuplicate, .pass = Pass::Closure},
    Stage{.brick = "fixed", .option = Option::PresolveFixed, .pass = Pass::Closure},
    Stage{.brick = "empty", .option = Option::PresolveEmpty, .pass = Pass::Closure},
    Stage{.brick = "singleton", .option = Option::PresolveSingle, .pass = Pass::Closure},
};

struct Partner
{
    Real scale;
    Real lower;
    Real upper;
    Status status;
    Real multiplier;
};

constexpr std::array kPartners{
    Partner{.scale = 1.0, .lower = 4.0, .upper = 20.0, .status = Status::Lower, .multiplier = 3.0},
    Partner{.scale = -1.0,
            .lower = -20.0,
            .upper = -4.0,
            .status = Status::Upper,
            .multiplier = -3.0},
};

Model pinned_by(const Partner &partner)
{
    const std::array columns{column(0.0, 10.0), column(1.0, 1.0)};
    const std::array lines{
        row({term(0, 2.0), term(1, 4.0)}, 0.0, 8.0),
        row({term(0, partner.scale), term(1, 2.0 * partner.scale)}, partner.lower, partner.upper),
    };
    return model_of(columns, lines);
}

struct Sample
{
    Draft draft;
    Reduction reduction;
    Sides used;
    Program user;
    Program inner;
};

bool same_records(const Program &program, const Corner &left, const Corner &right)
{
    const std::vector<Status> before = statuses_of(left);
    const std::vector<Status> after = statuses_of(right);
    for (std::size_t v = 0; v < before.size(); ++v)
    {
        const Range &sides = program.sides[v];
        if (before[v] != after[v] && !identical(sides.lower, sides.upper))
        {
            return false;
        }
    }
    return basics_of(left) == basics_of(right);
}

bool completed(const Program &program, std::span<const Mask> regular, Mask basics)
{
    const Mask columns = (Mask{1} << program.n()) - 1;
    for (const Mask mask : regular)
    {
        const Mask added = mask & ~basics;
        if ((mask & basics) == basics && (added & columns) == 0)
        {
            return true;
        }
    }
    return false;
}

bool present(const Program &program, Index variable, Status status)
{
    return admits(program, variable, status, 0.0);
}

Status rest_of(const Program &program, Index variable, Status first, Status second)
{
    if (present(program, variable, first))
    {
        return first;
    }
    return present(program, variable, second) ? second : Status::Zero;
}

Corner start_of(const Sample &sample, Mask basics)
{
    const Program &user = sample.user;
    Corner corner = slack_corner(sample.reduction.matrix);
    for (std::size_t j = 0; j < corner.columns.size(); ++j)
    {
        const Index v = to_index(j);
        const Status rest = rest_of(user, v, Status::Lower, Status::Upper);
        corner.columns[j] = holds(basics, v) ? Status::Basic : rest;
    }
    for (std::size_t i = 0; i < corner.rows.size(); ++i)
    {
        const Index v = user.n() + to_index(i);
        const Status rest = rest_of(user, v, Status::Upper, Status::Lower);
        corner.rows[i] = holds(basics, v) ? Status::Basic : rest;
    }
    return corner;
}

class PresolveBasisTest : public biyos::test::Registered
{
  protected:
    Sample sample_of(biyos::test::Engine &random) { return sample_of(engine_, random); }

    Sample sample_of(Engine &engine, biyos::test::Engine &random)
    {
        Draft draft = random_draft(random);
        Reduction reduction = engine.reduce(model_of(draft.columns, draft.lines), timing_);
        Sides used = below(random, 2) == 0 ? sides_of(reduction.matrix)
                                           : node_of(random, draft, reduction.matrix);
        Program user = given(draft, reduction.matrix, used);
        Program inner = presolved(draft, reduction.matrix, used);
        return {.draft = std::move(draft),
                .reduction = std::move(reduction),
                .used = std::move(used),
                .user = std::move(user),
                .inner = std::move(inner)};
    }

    void expect_optima(Engine &engine)
    {
        biyos::test::Engine random(1);
        for (Index draft = 0; draft < kDrafts; ++draft)
        {
            SCOPED_TRACE(draft);
            const Sample sample = sample_of(engine, random);
            ASSERT_FALSE(sample.reduction.conflict.has_value());
            const std::vector<Optimum> optima =
                optima_of(sample.inner, regular_bases(sample.inner));
            ASSERT_FALSE(optima.empty());
            for (const Optimum &optimum : optima)
            {
                Corner corner = optimum.corner;
                engine.undo(sample.reduction, sample.used.box(), corner.vertex());
                expect_optimal(sample.user, corner, optimum.values);
            }
            ASSERT_FALSE(HasFailure());
        }
    }

    void expect_optimal(const Program &user, const Corner &corner, std::span<const Real> values)
    {
        Basis basis = user.matrix;
        basis.chosen = members_of(basics_of(corner));
        ASSERT_EQ(to_index(basis.chosen.size()), user.m());
        Lu lu(tolerances_, 1.0);
        const Deficiency &deficiency = lu.factor(basis.source(), basis.chosen, kThreshold, timing_);
        ASSERT_TRUE(deficiency.rejected.empty());
        const std::vector<Status> statuses = statuses_of(corner);
        std::vector<Real> point = resting_values(user, statuses);
        std::vector<Real> x = right_side(user, point);
        lu.solve(x);
        for (std::size_t k = 0; k < x.size(); ++k)
        {
            point[to_size(basis.chosen[k])] = x[k];
        }
        EXPECT_TRUE(inside(user, point));
        expect_near(point, values);
        std::vector<Real> lambda = costs_at(user, basis.chosen);
        lu.solve_transposed(lambda);
        expect_signs(user, corner, reduced_costs(user, lambda));
    }

    void expect_signs(const Program &user, const Corner &corner, std::span<const Real> reduced)
    {
        const std::vector<Status> statuses = statuses_of(corner);
        for (std::size_t v = 0; v < statuses.size(); ++v)
        {
            EXPECT_TRUE(admits(user, to_index(v), statuses[v], reduced[v])) << v;
        }
        expect_near(reduced.first(corner.z.size()), corner.z);
        expect_near(reduced.subspan(corner.z.size()), corner.lambda);
    }

    void expect_sides(const Program &inner, const Corner &corner)
    {
        const std::vector<Status> statuses = statuses_of(corner);
        for (std::size_t v = 0; v < statuses.size(); ++v)
        {
            if (statuses[v] != Status::Zero)
            {
                EXPECT_TRUE(present(inner, to_index(v), statuses[v])) << v;
            }
        }
    }

    void expect_near(std::span<const Real> left, std::span<const Real> right)
    {
        ASSERT_EQ(left.size(), right.size());
        for (std::size_t k = 0; k < left.size(); ++k)
        {
            EXPECT_NEAR(left[k], right[k], kNear) << k;
        }
    }

    TimingTree tree_;
    Timing timing_{env_.stream(), tree_};
    Tolerances tolerances_{Lookup(env_.options())};
    Engine engine_{env_.registry(), Lookup(env_.options())};
    Engine merging_{env_.registry(), Lookup(env_.options()), kMergeFirst};
};

}

TEST_F(PresolveBasisTest, Optimal)
{
    expect_optima(engine_);
}

TEST_F(PresolveBasisTest, MergeFirst)
{
    for (const Partner &partner : kPartners)
    {
        SCOPED_TRACE(partner.scale);
        const Reduction reduction = merging_.reduce(pinned_by(partner), timing_);
        ASSERT_EQ(reduction.steps.front().row, 1);
        ASSERT_TRUE(reduction.matrix.column(0).booked);
        Corner corner = slack_corner(reduction.matrix);
        const Corner inner = corner;
        corner.z = {3.0, 0.0};
        merging_.undo(reduction, sides_of(reduction.matrix).box(), corner.vertex());
        EXPECT_EQ(corner.rows, (std::vector{Status::Basic, partner.status}));
        EXPECT_EQ(corner.columns, (std::vector{Status::Basic, Status::Lower}));
        EXPECT_EQ(corner.lambda, (std::vector{0.0, partner.multiplier}));
        EXPECT_EQ(corner.z, (std::vector{0.0, -6.0}));
        merging_.forward(reduction, corner.statuses());
        EXPECT_EQ(corner.rows, inner.rows);
        EXPECT_EQ(corner.columns, inner.columns);
    }
}

TEST_F(PresolveBasisTest, MergeFirstDuals)
{
    for (const Partner &partner : kPartners)
    {
        SCOPED_TRACE(partner.scale);
        const Reduction reduction = merging_.reduce(pinned_by(partner), timing_);
        std::vector<Real> lambda{0.0, 0.0};
        std::vector<Real> z{3.0, 0.0};
        const Multipliers multipliers{.rows = lambda, .bounds = z};
        merging_.undo(reduction, sides_of(reduction.matrix).box(), multipliers);
        EXPECT_EQ(lambda, (std::vector{0.0, partner.multiplier}));
        EXPECT_EQ(z, (std::vector{0.0, -6.0}));
        merging_.forward(reduction, multipliers);
        EXPECT_EQ(lambda, (std::vector{0.0, 0.0}));
        EXPECT_EQ(z, (std::vector{3.0, 0.0}));
    }
}

TEST_F(PresolveBasisTest, MergeFirstOptimal)
{
    expect_optima(merging_);
}

TEST_F(PresolveBasisTest, RoundTrip)
{
    biyos::test::Engine random(2);
    for (Index draft = 0; draft < kDrafts; ++draft)
    {
        const Sample sample = sample_of(random);
        for (const Optimum &optimum : optima_of(sample.inner, regular_bases(sample.inner)))
        {
            Corner mapped = optimum.corner;
            engine_.undo(sample.reduction, sample.used.box(), mapped.vertex());
            Corner back = mapped;
            engine_.forward(sample.reduction, back.statuses());
            ASSERT_TRUE(same_records(sample.inner, back, optimum.corner)) << draft;
            back.lambda = optimum.corner.lambda;
            back.z = optimum.corner.z;
            engine_.undo(sample.reduction, sample.used.box(), back.vertex());
            ASSERT_EQ(statuses_of(back), statuses_of(mapped)) << draft;
        }
    }
}

TEST_F(PresolveBasisTest, Independent)
{
    biyos::test::Engine random(3);
    for (Index draft = 0; draft < kDrafts; ++draft)
    {
        const Sample sample = sample_of(random);
        const std::vector<Mask> regular = regular_bases(sample.user);
        for (const Mask basics : regular)
        {
            Corner corner = start_of(sample, basics);
            engine_.forward(sample.reduction, corner.statuses());
            const Mask forwarded = basics_of(corner);
            EXPECT_EQ(forwarded & sample.inner.basic, sample.inner.basic) << draft;
            EXPECT_EQ(forwarded & sample.inner.resting, 0U) << draft;
            ASSERT_TRUE(completed(sample.inner, regular, forwarded)) << draft;
            expect_sides(sample.inner, corner);
            ASSERT_FALSE(HasFailure()) << draft;
        }
    }
}

TEST_F(PresolveBasisTest, EveryPair)
{
    std::array<std::array<Index, kBricks>, kBricks> met{};
    biyos::test::Engine random(1);
    for (Index draft = 0; draft < kDrafts; ++draft)
    {
        std::array<Index, kBricks> steps{};
        for (const Step &step : sample_of(random).reduction.steps)
        {
            ++steps[step.slot];
        }
        for (std::size_t a = 0; a < kBricks; ++a)
        {
            for (std::size_t b = 0; b < kBricks; ++b)
            {
                const Index needed = a == b ? 2 : 1;
                met[a][b] += steps[a] >= needed && steps[b] >= needed ? 1 : 0;
            }
        }
    }
    for (std::size_t a = 0; a < kBricks; ++a)
    {
        for (std::size_t b = 0; b < kBricks; ++b)
        {
            EXPECT_GT(met[a][b], 0) << a << ' ' << b;
        }
    }
}
