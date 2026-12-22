#include "allocations.hpp"
#include "core/env/error.hpp"
#include "core/numbers.hpp"
#include "picture.hpp"
#include "tree/domain.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <limits>
#include <new>
#include <string>
#include <vector>

namespace
{

using biyos::Error;
using biyos::Real;
using biyos::to_index;
using biyos::test::PendingFailure;
using biyos::test::picture;
using biyos::tree::Box;
using biyos::tree::Change;
using biyos::tree::Side;

constexpr Real kInf = std::numeric_limits<Real>::infinity();
constexpr std::array<Real, 4> kLower{0.0, -kInf, -5.0, 0.0};
constexpr std::array<Real, 4> kUpper{kInf, kInf, kInf, kInf};
constexpr std::size_t kAttempts = 100;

std::vector<Change> rising(Real value, std::size_t length)
{
    std::vector<Change> changes;
    for (std::size_t k = 0; k < length; ++k)
    {
        changes.push_back({
            .column = to_index(k % kLower.size()),
            .side = Side::Lower,
            .value = value,
        });
    }
    return changes;
}

template <typename Action> bool exhausted(std::size_t successes, Action action)
{
    const PendingFailure failure(successes);
    try
    {
        action();
    }
    catch (const std::bad_alloc &)
    {
        return true;
    }
    return false;
}

template <typename Subject> std::size_t failures(Subject (*prepare)(), void (*action)(Subject &))
{
    Subject wanted = prepare();
    action(wanted);
    for (std::size_t successes = 0; successes < kAttempts; ++successes)
    {
        Subject subject = prepare();
        const std::string before = picture(subject);
        if (!exhausted(successes, [&] { action(subject); }))
        {
            EXPECT_EQ(picture(subject), picture(wanted));
            return successes;
        }
        EXPECT_EQ(picture(subject), before) << "after " << successes << " allocations";
        action(subject);
        EXPECT_EQ(picture(subject), picture(wanted));
    }
    return kAttempts;
}

Box fresh_box()
{
    return Box(kLower, kUpper);
}

void tighten(Box &box)
{
    static const std::vector<Change> changes = rising(1.0, 6);
    box.apply(changes);
}

void loosen(Box &box)
{
    constexpr std::array<Change, 2> kChanges{{
        {.column = 0, .side = Side::Lower, .value = 2.0},
        {.column = 0, .side = Side::Lower, .value = 1.0},
    }};
    try
    {
        box.apply(kChanges);
    }
    catch (const Error &)
    {
        return;
    }
    ADD_FAILURE() << "a loosening list was applied";
}

}

TEST(AllocationTest, BoxApply)
{
    EXPECT_GT(failures(fresh_box, tighten), 0U);
    EXPECT_GT(failures(fresh_box, loosen), 0U);
}
