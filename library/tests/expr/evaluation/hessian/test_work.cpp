#include "core/numbers.hpp"
#include "expr/evaluation/hessian/work.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <vector>

namespace
{

using biyos::Choice;
using biyos::coloring_pays;
using biyos::kLanes;
using biyos::Method;
using biyos::method_of;
using biyos::Offset;
using biyos::sweeps_of;
using biyos::widths_of;

constexpr Offset kLength = 40;
constexpr std::size_t kDirections = 16;

Choice choice_of(Offset pushes, Method sweep)
{
    return {
        .pushes = pushes,
        .directions = kDirections,
        .length = kLength,
        .sweep = sweep,
    };
}

TEST(WorkTest, Widths)
{
    EXPECT_EQ(widths_of(1), (std::vector<std::size_t>{1}));
    EXPECT_EQ(widths_of(3), (std::vector<std::size_t>{1, 2, 3}));
    EXPECT_EQ(widths_of(kLanes), (std::vector<std::size_t>{1, 2, 4, 8, 16}));
}

TEST(WorkTest, Method)
{
    EXPECT_EQ(method_of(choice_of(kLength, Method::Dense)), Method::Dense);
    EXPECT_EQ(method_of(choice_of(kLength - 1, Method::Dense)), Method::Pushing);
    EXPECT_EQ(method_of(choice_of(kLength, Method::Coloring)), Method::Coloring);
    EXPECT_EQ(method_of(choice_of(kLength - 1, Method::Coloring)), Method::Pushing);
}

TEST(WorkTest, Coloring)
{
    for (const std::size_t directions : {kLanes + 1, 3 * kLanes})
    {
        SCOPED_TRACE(directions);
        const Choice large{
            .pushes = 0,
            .directions = directions,
            .length = kLength,
            .sweep = Method::Dense,
        };
        const Offset sweeps = sweeps_of(directions) * kLength;
        EXPECT_TRUE(coloring_pays(sweeps, large));
        EXPECT_FALSE(coloring_pays(sweeps + 1, large));
    }
}

}
