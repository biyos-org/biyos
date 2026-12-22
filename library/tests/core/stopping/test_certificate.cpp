#include "core/env/env.hpp"
#include "core/env/status.hpp"
#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "core/options/lookup.hpp"
#include "core/options/options.hpp"
#include "core/stopping/detection/certificate.hpp"
#include "core/stopping/stopping.hpp"

#include <gtest/gtest.h>

#include <limits>

namespace
{

using biyos::Env;
using biyos::kInfinity;
using biyos::Lookup;
using biyos::Option;
using biyos::Options;
using biyos::Real;
using biyos::TerminationStatus;
using biyos::stopping::Certificate;
using biyos::stopping::Check;
using biyos::stopping::Kind;
using biyos::stopping::Ray;
using biyos::stopping::Record;
using biyos::stopping::Verdict;

constexpr Real kNan = std::numeric_limits<Real>::quiet_NaN();

constexpr Real kMagnitude = 1e12;

Record rayed(Ray ray)
{
    Record record;
    record.ray = ray;
    return record;
}

class CertificateTest : public testing::Test
{
  protected:
    Check check(const Record &record) const { return Certificate(Lookup(options_)).check(record); }

    Check check(Ray ray) const { return check(rayed(ray)); }

    Env env_;
    Options options_{env_};
};

}

TEST_F(CertificateTest, Held)
{
    const Check held =
        check({.residual = 4e-7, .support = 2.0, .extent = 0.5, .magnitude = kMagnitude});
    EXPECT_EQ(held.kind, Kind::Detection);
    EXPECT_EQ(held.status, TerminationStatus::Infeasible);
    EXPECT_EQ(held.verdict, Verdict::Passed);
    EXPECT_EQ(held.value, 2e-7);
    EXPECT_EQ(held.scale, 1.0);
    EXPECT_EQ(held.threshold, 1e-6);
    EXPECT_EQ(
        check({.residual = 4e-6, .support = 2.0, .extent = 0.5, .magnitude = kMagnitude}).verdict,
        Verdict::Failed);
}

TEST_F(CertificateTest, Extent)
{
    const Check far =
        check({.residual = 4e-7, .support = 2.0, .extent = 10.0, .magnitude = kMagnitude});
    EXPECT_DOUBLE_EQ(far.value, 2e-6);
    EXPECT_EQ(far.verdict, Verdict::Failed);
}

TEST_F(CertificateTest, Homogeneous)
{
    const Check unit = check({.residual = 3e-7, .support = 1.0, .extent = 2.0, .magnitude = 1.0});
    const Check large = check({.residual = 3e-1, .support = 1e6, .extent = 2.0, .magnitude = 1e6});
    EXPECT_EQ(unit.verdict, Verdict::Passed);
    EXPECT_EQ(large.verdict, Verdict::Passed);
    EXPECT_DOUBLE_EQ(unit.value, large.value);
}

TEST_F(CertificateTest, Support)
{
    for (const Real support : {0.0, -1.0, kInfinity, kNan})
    {
        const Check check = this->check(
            {.residual = 0.0, .support = support, .extent = 1.0, .magnitude = kMagnitude});
        EXPECT_EQ(check.verdict, Verdict::Failed) << support;
        EXPECT_EQ(check.value, kInfinity) << support;
        EXPECT_EQ(check.status, TerminationStatus::Infeasible) << support;
    }
}

TEST_F(CertificateTest, Finite)
{
    EXPECT_EQ(
        check({.residual = kNan, .support = 1.0, .extent = 1.0, .magnitude = kMagnitude}).verdict,
        Verdict::Failed);
    EXPECT_EQ(check({.residual = kInfinity, .support = 1.0, .extent = 1.0, .magnitude = kMagnitude})
                  .verdict,
              Verdict::Failed);
    EXPECT_EQ(check({.residual = 0.0, .support = 1.0, .extent = kInfinity, .magnitude = kMagnitude})
                  .verdict,
              Verdict::Failed);
}

TEST_F(CertificateTest, Tolerance)
{
    options_.set_double(Option::StatRel, 1e-9);
    EXPECT_EQ(
        check({.residual = 4e-7, .support = 2.0, .extent = 0.5, .magnitude = kMagnitude}).verdict,
        Verdict::Failed);
    options_.set_double(Option::StatRel, 1e-6);
    options_.set_double(Option::StatAbs, 1e-8);
    const Check capped =
        check({.residual = 4e-7, .support = 2.0, .extent = 0.5, .magnitude = kMagnitude});
    EXPECT_EQ(capped.threshold, 1e-8);
    EXPECT_EQ(capped.verdict, Verdict::Failed);
}

TEST_F(CertificateTest, Unchecked)
{
    const Check check = this->check(Record{});
    EXPECT_EQ(check.kind, Kind::Detection);
    EXPECT_EQ(check.verdict, Verdict::Skipped);
}

TEST_F(CertificateTest, Cancellation)
{
    const Check loose = check({.residual = 4e-7, .support = 2.0, .extent = 0.5, .magnitude = 0.1});
    EXPECT_DOUBLE_EQ(loose.value, 4e-6);
    EXPECT_EQ(loose.verdict, Verdict::Failed);
    const Check held = check({.residual = 4e-7, .support = 2.0, .extent = 0.5, .magnitude = 1.0});
    EXPECT_DOUBLE_EQ(held.value, 4e-7);
    EXPECT_EQ(held.verdict, Verdict::Passed);
}

TEST_F(CertificateTest, SmallIterate)
{
    const Check small =
        check({.residual = 1.0, .support = 1.74e6, .extent = 0.03, .magnitude = 36.7});
    EXPECT_EQ(small.verdict, Verdict::Failed);
    EXPECT_GT(small.value, 1e-2);
}

TEST_F(CertificateTest, Constant)
{
    const Check exact = check({.residual = 0.0, .support = 2.0, .extent = 0.5, .magnitude = 0.0});
    EXPECT_EQ(exact.value, 0.0);
    EXPECT_EQ(exact.verdict, Verdict::Passed);
    for (const Real residual : {1e-300, kNan})
    {
        const Check left =
            check({.residual = residual, .support = 1e300, .extent = 0.5, .magnitude = 0.0});
        EXPECT_EQ(left.verdict, Verdict::Failed) << residual;
    }
}
