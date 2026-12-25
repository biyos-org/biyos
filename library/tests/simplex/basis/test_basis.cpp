#include "simplex/basis/basis.hpp"

#include "bases.hpp"
#include "core/basis/status.hpp"
#include "core/env/error.hpp"
#include "core/numbers.hpp"
#include "refusal.hpp"

#include <gtest/gtest.h>

#include <string>
#include <tuple>
#include <vector>

namespace
{

using biyos::ErrorKind;
using biyos::Index;
using biyos::basis::Status;
using biyos::simplex::Basis;
using biyos::simplex::Exchange;
using biyos::simplex::kVacant;
using biyos::test::failure;
using biyos::test::held;
using biyos::test::statuses_of;

constexpr Index kRows = 3;

std::vector<Status> mixed()
{
    return {Status::Upper, Status::Basic, Status::Zero, Status::Lower, Status::Basic};
}

template <typename Action> std::string refused(Action action)
{
    return failure(action, ErrorKind::Internal);
}

}

TEST(BasisTest, Header)
{
    const Basis basis(kRows, mixed());
    EXPECT_EQ(held(basis), (std::vector<Index>{1, 4, kVacant}));
    EXPECT_EQ(statuses_of(basis), mixed());
    EXPECT_EQ(basis.logical(0), 2);
    EXPECT_EQ(basis.logical(2), 4);
}

TEST(BasisTest, Logical)
{
    const Basis basis(kRows, mixed());
    EXPECT_EQ(refused([&] { std::ignore = basis.logical(-1); }),
              "internal error: basis: row -1 is out of range");
    EXPECT_EQ(refused([&] { std::ignore = basis.logical(kRows); }),
              "internal error: basis: row 3 is out of range");
    const Basis nothing(0, {Status::Zero});
    refused([&] { std::ignore = nothing.logical(0); });
}

TEST(BasisTest, Empty)
{
    const Basis nothing(0, {});
    EXPECT_TRUE(nothing.header().empty());
    EXPECT_TRUE(nothing.statuses().empty());
    const Basis free(0, {Status::Zero, Status::Lower});
    EXPECT_TRUE(free.header().empty());
    const Basis vacant(1, {Status::Lower});
    EXPECT_EQ(held(vacant), std::vector<Index>{kVacant});
}

TEST(BasisTest, Sizes)
{
    EXPECT_NE(refused([] { Basis(-1, mixed()); }).find("-1 rows"), std::string::npos);
    EXPECT_NE(refused([] { Basis(6, mixed()); }).find("5 statuses"), std::string::npos);
    EXPECT_NE(refused([] { Basis(1, mixed()); }).find("than 1 rows"), std::string::npos);
    EXPECT_NE(refused([] { Basis(0, {Status::Basic}); }).find("than 0 rows"), std::string::npos);
}

TEST(BasisTest, Move)
{
    Basis basis(kRows, mixed());
    basis.move(0, Status::Lower);
    basis.move(3, Status::Zero);
    EXPECT_EQ(basis.statuses()[0], Status::Lower);
    EXPECT_EQ(basis.statuses()[3], Status::Zero);
    EXPECT_EQ(held(basis), (std::vector<Index>{1, 4, kVacant}));
    const std::vector<Status> before = statuses_of(basis);
    EXPECT_NE(refused([&] { basis.move(1, Status::Lower); }).find("1 is basic"), std::string::npos);
    refused([&] { basis.move(0, Status::Basic); });
    refused([&] { basis.move(-1, Status::Lower); });
    refused([&] { basis.move(5, Status::Lower); });
    EXPECT_EQ(statuses_of(basis), before);
}

TEST(BasisTest, Exchange)
{
    Basis basis(kRows, mixed());
    basis.exchange({.position = 0, .entering = 3, .leaving = Status::Upper});
    EXPECT_EQ(held(basis), (std::vector<Index>{3, 4, kVacant}));
    EXPECT_EQ(basis.statuses()[1], Status::Upper);
    EXPECT_EQ(basis.statuses()[3], Status::Basic);
}

TEST(BasisTest, ExchangeRefusals)
{
    Basis basis(kRows, mixed());
    const auto exchange = [&](Exchange change) { basis.exchange(change); };
    const Status lower = Status::Lower;
    refused([&] { exchange({.position = -1, .entering = 3, .leaving = lower}); });
    refused([&] { exchange({.position = kRows, .entering = 3, .leaving = lower}); });
    refused([&] { exchange({.position = 2, .entering = 3, .leaving = lower}); });
    refused([&] { exchange({.position = 0, .entering = -1, .leaving = lower}); });
    refused([&] { exchange({.position = 0, .entering = 5, .leaving = lower}); });
    refused([&] { exchange({.position = 0, .entering = 1, .leaving = lower}); });
    refused([&] { exchange({.position = 0, .entering = 3, .leaving = Status::Basic}); });
    EXPECT_EQ(statuses_of(basis), mixed());
    EXPECT_EQ(held(basis), (std::vector<Index>{1, 4, kVacant}));
}

TEST(BasisTest, Fill)
{
    Basis basis(kRows, mixed());
    refused([&] { basis.fill(0, 3); });
    refused([&] { basis.fill(kRows, 3); });
    refused([&] { basis.fill(2, 4); });
    EXPECT_EQ(statuses_of(basis), mixed());
    basis.fill(2, 0);
    EXPECT_EQ(held(basis), (std::vector<Index>{1, 4, 0}));
    EXPECT_EQ(basis.statuses()[0], Status::Basic);
}
