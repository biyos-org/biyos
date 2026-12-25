#include "builders.hpp"
#include "core/events/event.hpp"
#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "core/timing/deadline.hpp"
#include "core/timing/timer.hpp"
#include "expr/analysis/curvature/shape.hpp"
#include "expr/forms/terms.hpp"
#include "fixture.hpp"
#include "quadratics.hpp"
#include "random.hpp"
#include "relax/components.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <numeric>
#include <optional>
#include <string>
#include <string_view>
#include <tuple>
#include <vector>

namespace
{

using biyos::Curvature;
using biyos::Deadline;
using biyos::Event;
using biyos::EventKind;
using biyos::EventLevel;
using biyos::Index;
using biyos::kInfinity;
using biyos::QuadraticTerm;
using biyos::Real;
using biyos::TimingTree;
using biyos::relax::Components;
using biyos::relax::Split;
using biyos::test::Engine;
using biyos::test::near_singular;
using biyos::test::pick;
using biyos::test::Quadratic;
using biyos::test::quadratic_of;
using biyos::test::singular_gram;
using biyos::test::SolverFixture;

using Entry = std::tuple<Index, Index, Real>;

constexpr Index kVariables = 2000;
constexpr Index kPairs = 100;
constexpr Index kLargest = 8;
constexpr Real kGap = 0x1p-40;
constexpr int kDraws = 200;

QuadraticTerm term(Index row, Index column, Real coefficient)
{
    return {.row = row, .column = column, .coefficient = coefficient};
}

std::vector<Entry> entries_of(const Quadratic &terms)
{
    std::vector<Entry> entries;
    for (const QuadraticTerm &held : terms)
    {
        entries.emplace_back(held.row, held.column, held.coefficient);
    }
    return entries;
}

Quadratic pair(Index first, Real cross)
{
    const Index second = first + 1;
    return {term(first, first, 1.0), term(first, second, cross), term(second, second, 1.0)};
}

Quadratic negated(Quadratic terms)
{
    for (QuadraticTerm &held : terms)
    {
        held.coefficient = -held.coefficient;
    }
    return terms;
}

Quadratic joined(const std::vector<Quadratic> &parts)
{
    Quadratic terms;
    for (const Quadratic &part : parts)
    {
        terms.insert(terms.end(), part.begin(), part.end());
    }
    return terms;
}

class PartFixture : public SolverFixture
{
  protected:
    Components components(const Deadline *deadline = nullptr)
    {
        return {kVariables, solver(), timing(), deadline};
    }

    Deadline limit() const { return {lookup_, env_->clock(), env_->interrupt()}; }

    void stop_at(std::string_view phase, std::string_view edge)
    {
        const auto stop = [this, phase, edge](const Event &event)
        {
            if (!stopped_ && event.text == phase && event.fields.front().value == edge)
            {
                stopped_ = true;
                env_->interrupt().request();
            }
        };
        env_->events().add_hook(EventKind::Span, EventLevel::Info, stop);
    }

    void listen()
    {
        const auto keep = [this](const Event &event) { spans_.push_back(event); };
        env_->events().add_hook(EventKind::Span, EventLevel::Info, keep);
    }

    std::vector<std::string> batches() const
    {
        std::vector<std::string> sizes;
        for (const Event &event : spans_)
        {
            if (event.text == "components")
            {
                sizes.push_back(event.fields.back().value);
            }
        }
        return sizes;
    }

    std::int64_t factors_apart() const
    {
        std::int64_t total = 0;
        for (const TimingTree::Node &node : tree_.nodes())
        {
            const bool apart =
                node.parent != TimingTree::kNone && tree_.nodes()[node.parent].name == "components";
            total += apart && node.name == "factor" ? node.count : 0;
        }
        return total;
    }

    std::vector<Event> spans_;

  private:
    bool stopped_ = false;
};

class SplitTest : public PartFixture
{
  protected:
    void expect_split(const Quadratic &terms, const Split &expected)
    {
        expect_equal(components().split(terms), expected);
    }

    static void expect_equal(const Split &found, const Split &expected)
    {
        EXPECT_EQ(entries_of(found.convex), entries_of(expected.convex));
        EXPECT_EQ(entries_of(found.concave), entries_of(expected.concave));
        EXPECT_EQ(entries_of(found.others), entries_of(expected.others));
    }
};

class ComponentTest : public PartFixture
{
  protected:
    Curvature curvature(const Quadratic &terms) { return components().curvature(terms); }

    Curvature beside_pairs(Real coefficient)
    {
        const Quadratic square{term(kVariables - 1, kVariables - 1, coefficient)};
        return curvature(joined({near_singular(kPairs), square}));
    }

    Quadratic block(Index smallest, Real shift)
    {
        const std::size_t spread = biyos::to_size(kLargest - smallest) + 1;
        const Index size = smallest + biyos::to_index(pick(engine_, spread));
        return quadratic_of(singular_gram(engine_, size), size, shift);
    }

    std::vector<Quadratic> bowls()
    {
        std::vector<Quadratic> blocks(2 + pick(engine_, 4));
        for (Quadratic &held : blocks)
        {
            held = block(1, 1.0);
        }
        return blocks;
    }

    std::vector<Index> shuffled()
    {
        std::vector<Index> variables(biyos::to_size(kVariables));
        std::iota(variables.begin(), variables.end(), 0);
        std::ranges::shuffle(variables, engine_);
        return variables;
    }

    Quadratic scattered(const std::vector<Quadratic> &blocks)
    {
        const std::vector<Index> places = shuffled();
        Quadratic terms{term(places.back(), places.back(), 0.0)};
        for (std::size_t k = 0; k < blocks.size(); ++k)
        {
            const std::size_t first = k * biyos::to_size(kLargest);
            for (const QuadraticTerm &held : blocks[k])
            {
                const auto [low, high] = std::minmax(places[first + biyos::to_size(held.row)],
                                                     places[first + biyos::to_size(held.column)]);
                terms.push_back(term(low, high, held.coefficient));
            }
        }
        std::ranges::shuffle(terms, engine_);
        return terms;
    }

    Engine engine_{20261224};
};

}

TEST_F(SplitTest, Empty)
{
    expect_split({}, {});
    expect_split({term(0, 0, 0.0), term(0, 1, -0.0)}, {});
}

TEST_F(SplitTest, Whole)
{
    const Quadratic bowl{term(0, 0, 1.0), term(0, 1, 1.0), term(1, 1, 1.0)};
    const Quadratic dome{term(0, 0, -1.0), term(0, 1, 1.0), term(1, 1, -1.0)};
    expect_split(bowl, {.convex = bowl, .concave = {}, .others = {}});
    expect_split(dome, {.convex = {}, .concave = dome, .others = {}});
}

TEST_F(SplitTest, Separable)
{
    expect_split({term(0, 0, 1.0), term(1, 1, -1.0), term(2, 2, 0.5), term(3, 3, -4.0)},
                 {.convex = {term(0, 0, 1.0), term(2, 2, 0.5)},
                  .concave = {term(1, 1, -1.0), term(3, 3, -4.0)},
                  .others = {}});
}

TEST_F(SplitTest, Saddle)
{
    const Quadratic saddle{term(0, 0, 1.0), term(0, 1, 0.5), term(1, 1, -1.0)};
    expect_split(saddle, {.convex = {}, .concave = {}, .others = saddle});
}

TEST_F(SplitTest, Bilinear)
{
    expect_split({term(0, 1, 1.0), term(2, 2, 1.0), term(2, 3, 1.0)},
                 {.convex = {},
                  .concave = {},
                  .others = {term(0, 1, 1.0), term(2, 2, 1.0), term(2, 3, 1.0)}});
}

TEST_F(SplitTest, Hollow)
{
    const Quadratic bowls{term(0, 0, 1.0),
                          term(0, 1, 1.0),
                          term(1, 1, 1.0),
                          term(2, 2, 1.0),
                          term(2, 3, 1.0),
                          term(3, 3, 1.0)};
    const Quadratic hollow{term(4, 4, 1.0), term(4, 5, 1.0)};
    Quadratic terms = bowls;
    terms.insert(terms.end(), hollow.begin(), hollow.end());
    expect_split(terms, {.convex = bowls, .concave = {}, .others = hollow});
    EXPECT_EQ(factors(), 1);
}

TEST_F(SplitTest, OnePart)
{
    expect_split({term(0, 0, 1.0),
                  term(2, 2, 3.0),
                  term(0, 1, 3.0),
                  term(1, 1, 1.0),
                  term(4, 4, 1.0),
                  term(3, 4, -1.0),
                  term(3, 3, 1.0)},
                 {.convex = {term(2, 2, 3.0), term(4, 4, 1.0), term(3, 4, -1.0), term(3, 3, 1.0)},
                  .concave = {},
                  .others = {term(0, 0, 1.0), term(0, 1, 3.0), term(1, 1, 1.0)}});
}

TEST_F(SplitTest, UnprovedUnion)
{
    Quadratic terms = near_singular(1);
    expect_split(terms, {.convex = terms, .concave = {}, .others = {}});
    for (Index j = 2; j < kVariables; ++j)
    {
        terms.push_back(term(j, j, 1.0));
    }
    expect_split(terms, {.convex = terms, .concave = {}, .others = {}});
}

TEST_F(SplitTest, Repeated)
{
    Components components = this->components();
    components.split(Quadratic{term(0, 0, 1.0), term(0, 1, 1.0), term(1, 1, 1.0)});
    const Split found = components.split(Quadratic{term(0, 0, 1.0), term(1, 1, -1.0)});
    EXPECT_EQ(entries_of(found.convex), (std::vector<Entry>{{0, 0, 1.0}}));
    EXPECT_EQ(entries_of(found.concave), (std::vector<Entry>{{1, 1, -1.0}}));
}

TEST_F(SplitTest, Late)
{
    const Deadline deadline = limit();
    env_->interrupt().request();
    const Split found = components(&deadline).split(Quadratic{term(0, 0, 1.0), term(1, 1, -1.0)});
    EXPECT_TRUE(found.convex.empty());
    EXPECT_TRUE(found.concave.empty());
    EXPECT_EQ(found.others.size(), 2U);
}

TEST_F(SplitTest, Resumed)
{
    std::optional<Deadline> deadline;
    Components components = this->components(&deadline.emplace(limit()));
    const Quadratic bowl = pair(0, 1.0);
    const Quadratic dome = negated(pair(2, 1.0));
    const Quadratic parts = joined({bowl, dome});
    stop_at("factor", "end");
    expect_equal(components.split(parts), {.convex = bowl, .concave = {}, .others = dome});
    expect_equal(components.split(parts), {.convex = {}, .concave = {}, .others = parts});
    deadline.emplace(limit());
    const Quadratic saddle = pair(0, 3.0);
    expect_equal(components.split(joined({saddle, dome})),
                 {.convex = {}, .concave = dome, .others = saddle});
    expect_equal(components.split(parts), {.convex = bowl, .concave = dome, .others = {}});
}

TEST_F(SplitTest, Spans)
{
    listen();
    const Quadratic bowls = near_singular(kPairs);
    const Quadratic saddle{term(kVariables - 2, kVariables - 1, 1.0)};
    components().split(joined({bowls, saddle}));
    EXPECT_EQ(batches(), std::vector<std::string>(2, std::to_string(kPairs)));
    components().split(negated(bowls));
    EXPECT_EQ(batches(), std::vector<std::string>(4, std::to_string(kPairs)));
}

TEST_F(ComponentTest, Zero)
{
    EXPECT_EQ(curvature({}), Curvature::Affine);
    EXPECT_EQ(curvature({term(0, 0, 0.0), term(0, 1, -0.0)}), Curvature::Affine);
    EXPECT_EQ(factors(), 0);
}

TEST_F(ComponentTest, Padded)
{
    for (const QuadraticTerm &zero : {term(2, 2, 0.0), term(1, 2, 0.0), term(3, 4, -0.0)})
    {
        Quadratic terms = pair(0, 1.0);
        terms.push_back(zero);
        EXPECT_EQ(curvature(terms), Curvature::Convex) << zero.row << " " << zero.column;
        EXPECT_EQ(curvature(negated(terms)), Curvature::Concave) << zero.row << " " << zero.column;
    }
}

TEST_F(ComponentTest, Squares)
{
    Quadratic squares;
    for (Index j = 0; j < kVariables; ++j)
    {
        squares.push_back(term(j, j, 1.0));
    }
    EXPECT_EQ(curvature(squares), Curvature::Convex);
    EXPECT_EQ(curvature(negated(squares)), Curvature::Concave);
    squares.back().coefficient = -1.0;
    EXPECT_EQ(curvature(squares), Curvature::Unknown);
    EXPECT_EQ(factors(), 0);
}

TEST_F(ComponentTest, Extreme)
{
    using Limits = std::numeric_limits<Real>;
    EXPECT_EQ(beside_pairs(Limits::denorm_min()), Curvature::Convex);
    EXPECT_EQ(beside_pairs(-Limits::denorm_min()), Curvature::Unknown);
    EXPECT_EQ(beside_pairs(kInfinity), Curvature::Unknown);
    EXPECT_EQ(beside_pairs(Limits::quiet_NaN()), Curvature::Unknown);
}

TEST_F(ComponentTest, Disordered)
{
    const Quadratic twice{term(2, 2, 1.0), term(2, 2, 1.0)};
    const Quadratic opposed{term(2, 2, 1.0), term(2, 2, -3.0)};
    const Quadratic swapped{term(2, 2, 1.0), term(3, 2, 0.5), term(3, 3, 1.0)};
    const Quadratic both{term(2, 2, 1.0), term(2, 3, 3.0), term(3, 2, -3.0), term(3, 3, 1.0)};
    for (const Quadratic &other : {twice, opposed, swapped, both})
    {
        EXPECT_EQ(curvature(joined({pair(0, 1.0), other})), Curvature::Unknown) << other.size();
    }
}

TEST_F(ComponentTest, Hollow)
{
    const Quadratic hollow{term(2, 2, 1.0), term(2, 3, 1.0)};
    EXPECT_EQ(curvature(joined({pair(0, 1.0), hollow})), Curvature::Unknown);
    EXPECT_EQ(factors(), 0);
}

TEST_F(ComponentTest, Opposite)
{
    const Quadratic dome = negated(pair(2, 1.0));
    EXPECT_EQ(curvature(joined({pair(0, 1.0), dome})), Curvature::Unknown);
    EXPECT_EQ(factors(), 0);
}

TEST_F(ComponentTest, Indefinite)
{
    const Quadratic terms = joined({pair(0, 1.0), pair(2, 3.0), pair(4, 1.0)});
    EXPECT_EQ(curvature(terms), Curvature::Unknown);
    EXPECT_EQ(factors(), 3);
    EXPECT_EQ(curvature(negated(terms)), Curvature::Unknown);
}

TEST_F(ComponentTest, Union)
{
    const Quadratic pairs = near_singular(kPairs);
    EXPECT_EQ(curvature(pairs), Curvature::Convex);
    EXPECT_EQ(factors(), kPairs + 1);
    EXPECT_EQ(curvature(negated(pairs)), Curvature::Concave);
}

TEST_F(ComponentTest, Spans)
{
    listen();
    curvature(near_singular(kPairs));
    const std::size_t sent = spans_.size();
    EXPECT_EQ(batches(), std::vector<std::string>(2, std::to_string(kPairs)));
    EXPECT_EQ(factors_apart(), kPairs);
    spans_.clear();
    curvature(near_singular(2 * kPairs));
    EXPECT_EQ(spans_.size(), sent);
    EXPECT_EQ(batches(), std::vector<std::string>(2, std::to_string(2 * kPairs)));
    EXPECT_EQ(factors_apart(), 3 * kPairs);
}

TEST_F(ComponentTest, Once)
{
    listen();
    EXPECT_EQ(curvature(joined({pair(0, 1.0), pair(2, 1.0)})), Curvature::Convex);
    EXPECT_EQ(factors(), 1);
    EXPECT_EQ(curvature(pair(0, 3.0)), Curvature::Unknown);
    EXPECT_EQ(factors(), 2);
    EXPECT_TRUE(batches().empty());
}

TEST_F(ComponentTest, Late)
{
    const Deadline deadline = limit();
    stop_at("components", "begin");
    EXPECT_EQ(components(&deadline).curvature(near_singular(kPairs)), Curvature::Unknown);
    EXPECT_EQ(factors(), 1);
    EXPECT_EQ(components(&deadline).curvature(pair(0, 1.0)), Curvature::Unknown);
    EXPECT_EQ(components(&deadline).curvature({}), Curvature::Affine);
    EXPECT_EQ(factors(), 1);
}

TEST_F(ComponentTest, Resumed)
{
    std::optional<Deadline> deadline;
    Components components = this->components(&deadline.emplace(limit()));
    const Quadratic pairs = near_singular(kPairs);
    stop_at("components", "begin");
    EXPECT_EQ(components.curvature(pairs), Curvature::Unknown);
    deadline.emplace(limit());
    EXPECT_EQ(components.curvature(joined({pair(0, 3.0), pair(2, 1.0)})), Curvature::Unknown);
    EXPECT_EQ(components.curvature(pairs), Curvature::Convex);
}

TEST_F(ComponentTest, Planted)
{
    for (int draw = 0; draw < kDraws; ++draw)
    {
        SCOPED_TRACE(draw);
        std::vector<Quadratic> blocks = bowls();
        const Quadratic bowl = scattered(blocks);
        EXPECT_EQ(curvature(bowl), Curvature::Convex);
        EXPECT_EQ(curvature(negated(bowl)), Curvature::Concave);
        blocks.back() = negated(blocks.back());
        EXPECT_EQ(curvature(scattered(blocks)), Curvature::Unknown);
        blocks.back() = block(2, -kGap);
        const Quadratic saddle = scattered(blocks);
        EXPECT_EQ(curvature(saddle), Curvature::Unknown);
        EXPECT_EQ(curvature(negated(saddle)), Curvature::Unknown);
    }
}
