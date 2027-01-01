#include "ipm/utils/rest.hpp"

#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "core/stopping/stopping.hpp"
#include "ipm/globalize/globalize.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <limits>

namespace
{

using biyos::kInfinity;
using biyos::Real;
using biyos::ipm::kArmijo;
using biyos::ipm::Rest;
using biyos::stopping::Errors;

constexpr Errors kErrors{1e-3, 1e-2, 1e-1};

Errors scaled(std::size_t k, Real factor)
{
    Errors errors = kErrors;
    errors[k] *= factor;
    return errors;
}

void pass(Rest &rest, const Errors &errors)
{
    rest.watch(errors);
    rest.note(true);
}

bool rests(Rest &rest, const Errors &errors)
{
    rest.watch(errors);
    return rest.reached();
}

}

TEST(RestTest, Twice)
{
    Rest rest;
    EXPECT_FALSE(rests(rest, kErrors));
    rest.note(true);
    EXPECT_FALSE(rests(rest, kErrors));
    rest.note(true);
    EXPECT_TRUE(rests(rest, kErrors));
}

TEST(RestTest, Proven)
{
    Rest rest;
    pass(rest, kErrors);
    rest.watch(kErrors);
    rest.note(false);
    pass(rest, kErrors);
    EXPECT_FALSE(rests(rest, kErrors));
    rest.note(true);
    EXPECT_TRUE(rests(rest, kErrors));
}

TEST(RestTest, Cleared)
{
    Rest rest;
    pass(rest, kErrors);
    rest.clear();
    pass(rest, scaled(0, 5.0));
    EXPECT_FALSE(rests(rest, kErrors));
}

TEST(RestTest, Fallen)
{
    for (std::size_t k = 0; k < kErrors.size(); ++k)
    {
        SCOPED_TRACE(k);
        Rest rest;
        const Errors fallen = scaled(k, 0.5);
        pass(rest, kErrors);
        pass(rest, kErrors);
        EXPECT_FALSE(rests(rest, fallen));
        rest.note(true);
        EXPECT_FALSE(rests(rest, fallen));
        rest.note(true);
        EXPECT_TRUE(rests(rest, fallen));
    }
}

TEST(RestTest, Turns)
{
    Rest rest;
    pass(rest, scaled(0, 0.5));
    pass(rest, scaled(1, 0.5));
    EXPECT_FALSE(rests(rest, scaled(0, 0.5)));
    rest.note(true);
    EXPECT_TRUE(rests(rest, scaled(1, 0.5)));
}

TEST(RestTest, Undone)
{
    Rest rest;
    pass(rest, kErrors);
    pass(rest, scaled(1, 5.0));
    EXPECT_TRUE(rests(rest, kErrors));
}

TEST(RestTest, Fraction)
{
    Rest rest;
    pass(rest, kErrors);
    pass(rest, kErrors);
    EXPECT_TRUE(rests(rest, scaled(2, 1.0 - 0.5 * kArmijo)));
    EXPECT_FALSE(rests(rest, scaled(2, 1.0 - 2.0 * kArmijo)));
}

TEST(RestTest, Unknown)
{
    constexpr Real kNan = std::numeric_limits<Real>::quiet_NaN();
    Rest rest;
    pass(rest, {kNan, kInfinity, 0.0});
    pass(rest, {kNan, kInfinity, 0.0});
    EXPECT_TRUE(rests(rest, {kNan, kInfinity, 0.0}));
    EXPECT_FALSE(rests(rest, kErrors));
}
