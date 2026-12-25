#include "builders.hpp"
#include "core/numbers.hpp"
#include "core/timing/deadline.hpp"
#include "expr/forms/terms.hpp"
#include "fixture.hpp"
#include "quadratics.hpp"
#include "relax/components.hpp"

#include <gtest/gtest.h>

#include <tuple>
#include <vector>

namespace
{

using biyos::Deadline;
using biyos::Index;
using biyos::QuadraticTerm;
using biyos::Real;
using biyos::relax::Components;
using biyos::relax::Split;
using biyos::test::near_singular;
using biyos::test::Quadratic;
using biyos::test::SolverFixture;

using Entry = std::tuple<Index, Index, Real>;

constexpr Index kVariables = 2000;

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

class SplitTest : public SolverFixture
{
  protected:
    Components components(const Deadline *deadline = nullptr)
    {
        return {kVariables, solver(), timing(), deadline};
    }

    void expect_split(const Quadratic &terms, const Split &expected)
    {
        const Split found = components().split(terms);
        EXPECT_EQ(entries_of(found.convex), entries_of(expected.convex));
        EXPECT_EQ(entries_of(found.concave), entries_of(expected.concave));
        EXPECT_EQ(entries_of(found.others), entries_of(expected.others));
    }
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
    const Quadratic pair = near_singular(1);
    expect_split(pair, {.convex = pair, .concave = {}, .others = {}});
    Quadratic terms = pair;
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
    const Deadline deadline(lookup_, env_->clock(), env_->interrupt());
    env_->interrupt().request();
    const Split found = components(&deadline).split(Quadratic{term(0, 0, 1.0), term(1, 1, -1.0)});
    EXPECT_TRUE(found.convex.empty());
    EXPECT_TRUE(found.concave.empty());
    EXPECT_EQ(found.others.size(), 2U);
}
