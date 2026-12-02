#include "biyos/biyos.h"
#include "capi/bricks/report.hpp"
#include "core/env/error.hpp"
#include "linalg/factor/factor.hpp"

#include <gtest/gtest.h>

#include <string>
#include <vector>

namespace
{

using biyos::Error;
using biyos::ErrorKind;
using biyos::capi::read_report;
using biyos::linalg::Report;

constexpr BIYOS_index kSize = 4;

class ReportTest : public testing::Test
{
  protected:
    Report read()
    {
        Report report{};
        read_report(rep, kSize, report);
        return report;
    }

    std::string wrong()
    {
        try
        {
            read();
        }
        catch (const Error &error)
        {
            EXPECT_EQ(error.kind(), ErrorKind::Brick);
            return error.what();
        }
        ADD_FAILURE() << "no error";
        return "";
    }

    std::vector<BIYOS_index> zeros{2, 0, 1, 3};
    BIYOS_factorrep rep{.size = sizeof(BIYOS_factorrep),
                        .zeroidx = zeros.data(),
                        .clm = BIYOS_FACTORCLM_EXACT,
                        .npos = 2,
                        .nneg = 1,
                        .nzero = 1,
                        .rank = 3,
                        .perturbed = 4,
                        .delayed = 1};
};

}

TEST_F(ReportTest, Copied)
{
    const Report report = read();
    EXPECT_EQ(report.claim, Report::Claim::Exact);
    EXPECT_EQ(report.inertia.positive, 2);
    EXPECT_EQ(report.inertia.negative, 1);
    EXPECT_EQ(report.inertia.zero, 1);
    EXPECT_EQ(report.rank, 3);
    EXPECT_EQ(report.perturbed, 4);
    EXPECT_EQ(report.delayed, 1);
    EXPECT_EQ(report.zeros, (std::vector<BIYOS_index>{2}));
}

TEST_F(ReportTest, Claims)
{
    rep.clm = BIYOS_FACTORCLM_NONE;
    EXPECT_EQ(read().claim, Report::Claim::None);
    rep.clm = BIYOS_FACTORCLM_PERTURBED;
    EXPECT_EQ(read().claim, Report::Claim::Perturbed);
}

TEST_F(ReportTest, Clamped)
{
    rep.nzero = 9;
    EXPECT_EQ(read().zeros, (std::vector<BIYOS_index>{2, 0, 1, 3}));
    rep.nzero = -2;
    EXPECT_TRUE(read().zeros.empty());
}

TEST_F(ReportTest, Claim)
{
    rep.clm = 3;
    EXPECT_EQ(wrong(), "brick: factor: reported claim 3");
}
