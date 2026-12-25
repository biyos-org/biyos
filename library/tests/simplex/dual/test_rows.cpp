#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "simplex/dual/rows.hpp"
#include "simplex/form/form.hpp"

#include <gtest/gtest.h>

#include <vector>

namespace
{

using biyos::Index;
using biyos::kInfinity;
using biyos::Real;
using biyos::simplex::Bounds;
using biyos::simplex::dual::Rows;

using Reals = std::vector<Real>;

const Bounds kSides{
    .lower = {0.0, -kInfinity, 1.0, 0.0},
    .upper = {kInfinity, 2.0, 1.0, 0.0},
    .allowances = {.lower = {0.125, 0.0, 0.25, 0.0}, .upper = {0.0, 0.5, 0.25, 0.0}},
};
const std::vector<Index> kHeader{2, 0, 1};

Reals excesses_of(const Rows &rows)
{
    return {rows.excesses().begin(), rows.excesses().end()};
}

}

TEST(RowTest, Excess)
{
    Rows rows(3);
    rows.measure(kSides, kHeader, Reals{-1.0, 3.0, 2.0, 9.0});
    EXPECT_EQ(excesses_of(rows), Reals({0.75, 0.875, 0.5}));
    EXPECT_EQ(rows.sum(), 2.125);
    rows.measure(kSides, kHeader, Reals{-0.125, 2.5, 0.75, 9.0});
    EXPECT_EQ(excesses_of(rows), Reals(3, 0.0));
    EXPECT_EQ(rows.sum(), 0.0);
    rows.measure(kSides, kHeader, Reals{5.0, -5.0, -kInfinity, 9.0});
    EXPECT_EQ(excesses_of(rows), Reals({kInfinity, 0.0, 0.0}));
}

TEST(RowTest, Kept)
{
    const Reals x{-1.0, 3.0, 2.0, 9.0};
    Rows rows(3);
    rows.measure(kSides, kHeader, x);
    rows.keep(1);
    EXPECT_EQ(excesses_of(rows), Reals({0.75, 0.0, 0.5}));
    EXPECT_EQ(rows.sum(), 2.125);
    rows.release(Reals{1.0, 1e-9, 1.0}, 1e-9);
    rows.measure(kSides, kHeader, x);
    EXPECT_EQ(excesses_of(rows), Reals({0.75, 0.0, 0.5}));
    EXPECT_EQ(rows.sum(), 2.125);
    rows.release(Reals{0.0, -1e-8, 0.0}, 1e-9);
    rows.measure(kSides, kHeader, x);
    EXPECT_EQ(excesses_of(rows), Reals({0.75, 0.875, 0.5}));
    rows.keep(0);
    rows.clear();
    rows.measure(kSides, kHeader, x);
    EXPECT_EQ(excesses_of(rows), Reals({0.75, 0.875, 0.5}));
}

TEST(RowTest, Charged)
{
    const Reals x{-1.0, 3.0, 2.0, 9.0};
    Rows rows(3);
    rows.measure(kSides, kHeader, x);
    rows.charge(2, 0.5);
    EXPECT_EQ(excesses_of(rows), Reals({0.75, 0.875, 0.0}));
    EXPECT_EQ(rows.sum(), 2.125);
    rows.measure(kSides, kHeader, x);
    EXPECT_EQ(excesses_of(rows), Reals({0.75, 0.875, 0.0}));
    EXPECT_EQ(rows.sum(), 2.125);
    rows.measure(kSides, kHeader, Reals{-1.0, 3.5, 2.0, 9.0});
    EXPECT_EQ(excesses_of(rows), Reals({0.75, 0.875, 1.0}));
    rows.uncharge();
    rows.measure(kSides, kHeader, x);
    EXPECT_EQ(excesses_of(rows), Reals({0.75, 0.875, 0.5}));
}

TEST(RowTest, Empty)
{
    Rows rows(0);
    rows.measure(kSides, {}, Reals{0.0, 0.0, 1.0, 0.0});
    EXPECT_TRUE(rows.excesses().empty());
}
