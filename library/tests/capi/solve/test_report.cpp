#include "biyos/biyos.h"
#include "core/stopping/stopping.hpp"
#include "handles.hpp"
#include "solved.hpp"
#include "tolerance.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace
{

using biyos::stopping::kComplementarity;
using biyos::stopping::kFeasibility;
using biyos::stopping::kStationarity;
using biyos::test::bit_patterns;
using biyos::test::Env;
using biyos::test::Model;
using biyos::test::solved;

struct Reading
{
    std::string name;
    BIYOS_int knd = 0;
    BIYOS_int vrd = 0;
    double val = 0.0;
    double scale = 0.0;
    double atol = 0.0;
    double rtol = 0.0;
    double tol = 0.0;
};

struct Band
{
    std::string_view name;
    BIYOS_int absolute;
    BIYOS_int relative;
    double atol;
    double rtol;
};

const Band kBands[] = {
    {kFeasibility, BIYOS_OPT_FEASTOLABS, BIYOS_OPT_FEASTOLREL, 1e-7, 2e-7},
    {kStationarity, BIYOS_OPT_STATTOLABS, BIYOS_OPT_STATTOLREL, 3e-4, 4e-6},
    {kComplementarity, BIYOS_OPT_COMPLTOLABS, BIYOS_OPT_COMPLTOLREL, 5e-4, 6e-6},
};

void build(BIYOS_model *mdl)
{
    const double lb[] = {0.0, 0.0};
    const BIYOS_index obj = 0;
    const BIYOS_index row = 1;
    const double cst = 5.0;
    const double rhs = 2.0;
    const BIYOS_index fun[] = {0, 0, 1, 1};
    const BIYOS_index var[] = {0, 1, 0, 1};
    const double lin[] = {-2.0, -4.0, 1.0, 1.0};
    const double quad[] = {1.0, 1.0};
    ASSERT_EQ(BIYOS_addvar(mdl, 2, nullptr, lb, nullptr, nullptr), BIYOS_OK);
    ASSERT_EQ(BIYOS_addfun(mdl, 2, nullptr), BIYOS_OK);
    ASSERT_EQ(BIYOS_addcstsp(mdl, 1, &obj, &cst), BIYOS_OK);
    ASSERT_EQ(BIYOS_addlinterm(mdl, 4, fun, var, lin), BIYOS_OK);
    ASSERT_EQ(BIYOS_addquadterm(mdl, 2, fun, var, var, quad), BIYOS_OK);
    ASSERT_EQ(BIYOS_addcon(mdl, 1, &row, &rhs, &rhs, nullptr), BIYOS_OK);
    ASSERT_EQ(BIYOS_addobj(mdl, 1, &obj, nullptr, nullptr, nullptr, nullptr), BIYOS_OK);
}

std::string name_of(const BIYOS_result *res, BIYOS_index idx)
{
    size_t len = 0;
    EXPECT_EQ(BIYOS_getrestestname(res, idx, 0, nullptr, &len), BIYOS_OK);
    std::string name(len, '\0');
    EXPECT_EQ(BIYOS_getrestestname(res, idx, len + 1, name.data(), &len), BIYOS_OK);
    return name;
}

Reading test_of(const BIYOS_result *res, BIYOS_index idx)
{
    Reading test{.name = name_of(res, idx)};
    const BIYOS_status status = BIYOS_getrestest(res,
                                                 idx,
                                                 &test.knd,
                                                 &test.vrd,
                                                 &test.val,
                                                 &test.scale,
                                                 &test.atol,
                                                 &test.rtol,
                                                 &test.tol);
    EXPECT_EQ(status, BIYOS_OK);
    return test;
}

std::vector<Reading> tests_of(const BIYOS_result *res)
{
    std::vector<Reading> tests;
    for (BIYOS_index idx = 0; idx < BIYOS_getnrestest(res); ++idx)
    {
        tests.push_back(test_of(res, idx));
    }
    return tests;
}

bool converges(const Reading &test)
{
    return test.knd == BIYOS_TESTKND_CONV;
}

bool failed(const Reading &test)
{
    return converges(test) && test.vrd == BIYOS_VRD_FAIL;
}

bool reached(const Reading &test)
{
    return test.knd == BIYOS_TESTKND_LIM && test.vrd == BIYOS_VRD_PASS;
}

std::ptrdiff_t count_named(const std::vector<Reading> &tests, std::string_view name)
{
    return std::ranges::count(tests, name, &Reading::name);
}

std::vector<Reading>::const_iterator named(const std::vector<Reading> &tests, std::string_view name)
{
    return std::ranges::find(tests, name, &Reading::name);
}

class ReadingTest : public testing::Test
{
  protected:
    void SetUp() override { build(model.get()); }

    void expect_refused(BIYOS_status status, const std::string &message) const
    {
        EXPECT_EQ(status, BIYOS_ERR_BADARG);
        EXPECT_EQ(env.message(), "invalid argument: " + message);
    }

    Env env;
    Model model{env};
};

TEST_F(ReadingTest, Local)
{
    ASSERT_EQ(BIYOS_setmdlintopt(model.get(), BIYOS_OPT_STOPPING, BIYOS_STOP_KKT), BIYOS_OK);
    BIYOS_result *res = solved(model.get());
    ASSERT_EQ(BIYOS_getresclm(res), BIYOS_CLM_LOCAL);
    const std::vector<Reading> tests = tests_of(res);
    EXPECT_EQ(count_named(tests, kFeasibility), 1);
    EXPECT_EQ(count_named(tests, kStationarity), 1);
    EXPECT_EQ(count_named(tests, kComplementarity), 1);
    for (const Reading &test : tests)
    {
        if (converges(test))
        {
            EXPECT_EQ(test.vrd, BIYOS_VRD_PASS) << test.name;
            EXPECT_LE(test.val, test.tol) << test.name;
        }
        else
        {
            EXPECT_NE(test.vrd, BIYOS_VRD_PASS) << test.name;
        }
    }
    EXPECT_EQ(BIYOS_freeres(res), BIYOS_OK);
}

TEST_F(ReadingTest, Tolerances)
{
    for (const Band &band : kBands)
    {
        ASSERT_EQ(BIYOS_setmdldblopt(model.get(), band.absolute, band.atol), BIYOS_OK);
        ASSERT_EQ(BIYOS_setmdldblopt(model.get(), band.relative, band.rtol), BIYOS_OK);
    }
    BIYOS_result *res = solved(model.get());
    ASSERT_EQ(BIYOS_getresclm(res), BIYOS_CLM_GLOBAL);
    const std::vector<Reading> tests = tests_of(res);
    for (const Band &band : kBands)
    {
        const auto test = named(tests, band.name);
        ASSERT_NE(test, tests.end()) << band.name;
        const std::vector<double> wanted{band.atol, band.rtol};
        EXPECT_EQ(bit_patterns({test->atol, test->rtol}), bit_patterns(wanted)) << band.name;
    }
    EXPECT_EQ(BIYOS_freeres(res), BIYOS_OK);
}

TEST_F(ReadingTest, Limit)
{
    ASSERT_EQ(BIYOS_setmdlintopt(model.get(), BIYOS_OPT_MAXITER, 1), BIYOS_OK);
    BIYOS_result *res = solved(model.get());
    EXPECT_EQ(BIYOS_getrestrm(res), BIYOS_TRM_ITERLIM);
    EXPECT_EQ(BIYOS_getresclm(res), BIYOS_CLM_NONE);
    const std::vector<Reading> tests = tests_of(res);
    const auto limit = std::ranges::find_if(tests, reached);
    ASSERT_NE(limit, tests.end());
    EXPECT_DOUBLE_EQ(limit->val, 1.0);
    EXPECT_DOUBLE_EQ(limit->tol, 1.0);
    EXPECT_EQ(std::ranges::count_if(tests, reached), 1);
    const auto stationarity = named(tests, kStationarity);
    ASSERT_NE(stationarity, tests.end());
    EXPECT_TRUE(failed(*stationarity));
    for (const Reading &test : tests)
    {
        if (converges(test))
        {
            const bool held = test.vrd == BIYOS_VRD_PASS;
            EXPECT_EQ(held, test.val <= test.tol) << test.name;
        }
    }
    EXPECT_EQ(BIYOS_freeres(res), BIYOS_OK);
}

TEST_F(ReadingTest, ShortBuffer)
{
    BIYOS_result *res = solved(model.get());
    const std::vector<Reading> tests = tests_of(res);
    const auto found = named(tests, kFeasibility);
    ASSERT_NE(found, tests.end());
    const auto idx = static_cast<BIYOS_index>(found - tests.begin());
    char buf[4] = {'x', 'x', 'x', 'x'};
    size_t len = 0;
    EXPECT_EQ(BIYOS_getrestestname(res, idx, 3, buf, &len), BIYOS_OK);
    EXPECT_EQ(len, kFeasibility.size());
    EXPECT_STREQ(buf, "fe");
    EXPECT_EQ(buf[3], 'x');
    EXPECT_EQ(BIYOS_freeres(res), BIYOS_OK);
}

TEST_F(ReadingTest, Unread)
{
    BIYOS_result *res = solved(model.get());
    const BIYOS_status status =
        BIYOS_getrestest(res, 0, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr);
    EXPECT_EQ(status, BIYOS_OK);
    EXPECT_EQ(BIYOS_freeres(res), BIYOS_OK);
}

TEST_F(ReadingTest, Arguments)
{
    BIYOS_result *res = solved(model.get());
    const BIYOS_index n = BIYOS_getnrestest(res);
    const std::string past = "test " + std::to_string(n) + ": unknown";
    BIYOS_int knd = 0;
    char buf[4] = {};
    size_t len = 0;
    expect_refused(
        BIYOS_getrestest(res, n, &knd, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr),
        past);
    expect_refused(
        BIYOS_getrestest(res, -1, &knd, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr),
        "test -1: unknown");
    expect_refused(BIYOS_getrestestname(res, n, 4, buf, &len), past);
    expect_refused(BIYOS_getrestestname(res, 0, 4, buf, nullptr), "argument 'len': is null");
    expect_refused(BIYOS_getrestestname(res, 0, 4, nullptr, &len), "argument 'buf': is null");
    EXPECT_EQ(BIYOS_freeres(res), BIYOS_OK);
}

TEST_F(ReadingTest, Null)
{
    size_t len = 0;
    EXPECT_EQ(BIYOS_getnrestest(nullptr), 0);
    EXPECT_EQ(
        BIYOS_getrestest(nullptr, 0, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr),
        BIYOS_ERR_BADARG);
    EXPECT_EQ(BIYOS_getrestestname(nullptr, 0, 0, nullptr, &len), BIYOS_ERR_BADARG);
}

}
