#include "core/env/error.hpp"
#include "core/numbers.hpp"
#include "linalg/factor/factor.hpp"

#include <gtest/gtest.h>

#include <limits>
#include <string>
#include <vector>

namespace
{

using biyos::Error;
using biyos::ErrorKind;
using biyos::Index;
using biyos::linalg::Inertia;
using biyos::linalg::Report;
using biyos::linalg::settle;

constexpr Index kSize = 4;

Report exact()
{
    Report report{};
    report.inertia = {.positive = 2, .negative = 1, .zero = 1};
    report.rank = 3;
    report.delayed = 1;
    report.zeros = {2};
    report.claim = Report::Claim::Exact;
    return report;
}

std::string wrong(Report report, Index size = kSize)
{
    try
    {
        settle(report, size, true);
    }
    catch (const Error &error)
    {
        EXPECT_EQ(error.kind(), ErrorKind::Brick);
        return error.what();
    }
    ADD_FAILURE() << "no error";
    return "";
}

}

TEST(ReportTest, Exact)
{
    Report report = exact();
    settle(report, kSize, true);
    EXPECT_EQ(report.inertia, (Inertia{.positive = 2, .negative = 1, .zero = 1}));
    EXPECT_EQ(report.rank, 3);
    EXPECT_EQ(report.delayed, 1);
    EXPECT_EQ(report.zeros, (std::vector<Index>{2}));
}

TEST(ReportTest, Perturbed)
{
    Report report = exact();
    report.claim = Report::Claim::Perturbed;
    report.perturbed = 2;
    settle(report, kSize, true);
    EXPECT_EQ(report.perturbed, 2);
}

TEST(ReportTest, Silent)
{
    Report report = exact();
    report.claim = Report::Claim::None;
    report.rank = -7;
    settle(report, kSize, true);
    EXPECT_EQ(report.rank, 0);
    EXPECT_EQ(report.inertia, (Inertia{.positive = 0, .negative = 0, .zero = 0}));
    EXPECT_TRUE(report.zeros.empty());
}

TEST(ReportTest, Uninformed)
{
    Report report = exact();
    report.inertia.positive = -5;
    report.inertia.negative = 9;
    settle(report, kSize, false);
    EXPECT_EQ(report.inertia, (Inertia{.positive = 0, .negative = 0, .zero = 1}));
}

TEST(ReportTest, Sorted)
{
    Report report = exact();
    report.inertia = {.positive = 1, .negative = 1, .zero = 2};
    report.zeros = {3, 1};
    settle(report, kSize, true);
    EXPECT_EQ(report.zeros, (std::vector<Index>{1, 3}));
}

TEST(ReportTest, Count)
{
    Report report = exact();
    report.rank = 5;
    EXPECT_EQ(wrong(report), "brick: factor: reported rank 5 for size 4");
    report = exact();
    report.delayed = -1;
    EXPECT_EQ(wrong(report), "brick: factor: reported delayed -1 for size 4");
}

TEST(ReportTest, Inertia)
{
    Report report = exact();
    report.inertia.negative = 2;
    EXPECT_EQ(wrong(report), "brick: factor: reported inertia 2 + 2 + 1 for size 4");
}

TEST(ReportTest, Overflow)
{
    constexpr Index kLarge = (std::numeric_limits<Index>::max)();
    constexpr Index kThird = 1000000000;
    Report report = exact();
    report.inertia = {.positive = kThird, .negative = kThird, .zero = kThird};
    EXPECT_EQ(wrong(report, kLarge),
              "brick: factor: reported inertia 1000000000 + 1000000000 + 1000000000 for size "
              "2147483647");
}

TEST(ReportTest, Exactness)
{
    Report report = exact();
    report.perturbed = 1;
    EXPECT_EQ(wrong(report), "brick: factor: reported 1 perturbed pivots with an exact claim");
}

TEST(ReportTest, Missing)
{
    Report report = exact();
    report.zeros.clear();
    EXPECT_EQ(wrong(report), "brick: factor: reported 0 zero pivot rows for zero 1");
}

TEST(ReportTest, Range)
{
    Report report = exact();
    report.zeros = {4};
    EXPECT_EQ(wrong(report), "brick: factor: reported zero pivot 4 out of range");
}

TEST(ReportTest, Twice)
{
    Report report = exact();
    report.inertia = {.positive = 1, .negative = 1, .zero = 2};
    report.zeros = {2, 2};
    EXPECT_EQ(wrong(report), "brick: factor: reported zero pivot 2 twice");
}
