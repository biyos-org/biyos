#include "core/numbers.hpp"
#include "expr/evaluation/hessian/work.hpp"

#include <gtest/gtest.h>

#include <cstddef>

namespace
{

using biyos::Choice;
using biyos::Method;
using biyos::method_of;
using biyos::Offset;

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

TEST(WorkTest, Method)
{
    EXPECT_EQ(method_of(choice_of(kLength, Method::Dense)), Method::Dense);
    EXPECT_EQ(method_of(choice_of(kLength - 1, Method::Dense)), Method::Pushing);
    EXPECT_EQ(method_of(choice_of(kLength, Method::Coloring)), Method::Coloring);
    EXPECT_EQ(method_of(choice_of(kLength - 1, Method::Coloring)), Method::Pushing);
}

}
