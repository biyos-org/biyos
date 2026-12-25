#include "biyos/biyos.h"
#include "handles.hpp"
#include "solved.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <vector>

namespace
{

using biyos::test::Env;
using biyos::test::Model;
using biyos::test::solved;
using Reals = std::vector<double>;
using Indices = std::vector<BIYOS_index>;
using Kinds = std::vector<BIYOS_int>;

constexpr double kNear = 1e-5;
constexpr double kUnset = 9.0;

void add_variables(BIYOS_model *mdl)
{
    const Kinds kinds{BIYOS_VARKND_INT, BIYOS_VARKND_BIN, BIYOS_VARKND_CONT};
    const Reals lower{0.0, 0.0, 0.0};
    const Reals upper{4.0, 1.0, 2.0};
    const BIYOS_status status =
        BIYOS_addvar(mdl, 3, kinds.data(), lower.data(), upper.data(), nullptr);
    ASSERT_EQ(status, BIYOS_OK);
}

void add_functions(BIYOS_model *mdl)
{
    ASSERT_EQ(BIYOS_addfun(mdl, 2, nullptr), BIYOS_OK);
    const Indices fun{0, 0, 0, 1, 1, 1};
    const Indices var{0, 1, 2, 0, 1, 2};
    const Reals coef{5.0, 4.0, 1.0, 6.0, 4.0, 2.0};
    ASSERT_EQ(BIYOS_addlinterm(mdl, 6, fun.data(), var.data(), coef.data()), BIYOS_OK);
}

void add_rows(BIYOS_model *mdl, double lower, double upper)
{
    const BIYOS_index row = 1;
    const BIYOS_index objective = 0;
    const BIYOS_int sense = BIYOS_OBJSENSE_MAX;
    const BIYOS_int prio = 0;
    const double weight = 1.0;
    ASSERT_EQ(BIYOS_addcon(mdl, 1, &row, &lower, &upper, nullptr), BIYOS_OK);
    ASSERT_EQ(BIYOS_addobj(mdl, 1, &objective, &sense, &prio, &weight, nullptr), BIYOS_OK);
}

void build(BIYOS_model *mdl, double lower, double upper)
{
    add_variables(mdl);
    add_functions(mdl);
    add_rows(mdl, lower, upper);
}

void build_capped(BIYOS_model *mdl, double side)
{
    const BIYOS_int kind = BIYOS_VARKND_INT;
    const double lower = 0.0;
    const double upper = 10.0;
    ASSERT_EQ(BIYOS_addvar(mdl, 1, &kind, &lower, &upper, nullptr), BIYOS_OK);
    ASSERT_EQ(BIYOS_addfun(mdl, 2, nullptr), BIYOS_OK);
    const Indices fun{0, 1};
    const Indices var{0, 0};
    const Reals coef{1.0, 1e-4};
    ASSERT_EQ(BIYOS_addlinterm(mdl, 2, fun.data(), var.data(), coef.data()), BIYOS_OK);
    add_rows(mdl, -BIYOS_INF, side);
}

double number_of(const BIYOS_result *res,
                 BIYOS_status (*reader)(const BIYOS_result *res, BIYOS_real *val))
{
    double value = kUnset;
    EXPECT_EQ(reader(res, &value), BIYOS_OK);
    return value;
}

Reals point_of(const BIYOS_result *res)
{
    Reals x(3, kUnset);
    EXPECT_EQ(BIYOS_getresxrg(res, 0, 3, x.data()), BIYOS_OK);
    return x;
}

void add_one(const BIYOS_event *, void *data)
{
    ++*static_cast<BIYOS_offset *>(data);
}

bool absent(double value)
{
    return std::isnan(value);
}

void expect_empty(BIYOS_model *mdl)
{
    BIYOS_result *res = solved(mdl);
    EXPECT_EQ(BIYOS_getrestrm(res), BIYOS_TRM_INFEAS);
    EXPECT_EQ(BIYOS_getresclm(res), BIYOS_CLM_GLOBAL);
    EXPECT_EQ(BIYOS_getresfit(res), BIYOS_FIT_NONE);
    EXPECT_EQ(BIYOS_getresprim(res), BIYOS_RES_NONE);
    EXPECT_EQ(BIYOS_getresdual(res), BIYOS_RES_NONE);
    EXPECT_TRUE(absent(number_of(res, BIYOS_getresobj)));
    EXPECT_EQ(number_of(res, BIYOS_getresbnd), -BIYOS_INF);
    EXPECT_TRUE(std::ranges::all_of(point_of(res), absent));
    EXPECT_EQ(BIYOS_freeres(res), BIYOS_OK);
}

class IntegerTest : public testing::Test
{
  protected:
    void watch(BIYOS_int kind, BIYOS_offset &seen) const
    {
        BIYOS_index id = -1;
        const BIYOS_status status =
            BIYOS_addenvhook(env.get(), add_one, &seen, kind, BIYOS_EVTLVL_INFO, &id);
        ASSERT_EQ(status, BIYOS_OK);
    }

    BIYOS_int fit_under(double side) const
    {
        const Model capped{env};
        build_capped(capped.get(), side);
        BIYOS_result *res = solved(capped.get());
        const BIYOS_int fit = BIYOS_getresfit(res);
        EXPECT_EQ(BIYOS_freeres(res), BIYOS_OK);
        return fit;
    }

    Env env;
    Model model{env};
};

}

TEST_F(IntegerTest, Optimum)
{
    build(model.get(), -BIYOS_INF, 21.0);
    BIYOS_offset nodes = 0;
    BIYOS_offset solutions = 0;
    watch(BIYOS_EVTKND_NODE, nodes);
    watch(BIYOS_EVTKND_SOL, solutions);
    BIYOS_result *res = solved(model.get());
    EXPECT_EQ(BIYOS_getrestrm(res), BIYOS_TRM_OPTIMAL);
    EXPECT_EQ(BIYOS_getresclm(res), BIYOS_CLM_GLOBAL);
    EXPECT_EQ(BIYOS_getresprim(res), BIYOS_RES_FEAS);
    EXPECT_NEAR(number_of(res, BIYOS_getresobj), 16.5, kNear);
    EXPECT_GE(number_of(res, BIYOS_getresbnd), number_of(res, BIYOS_getresobj));
    EXPECT_NEAR(number_of(res, BIYOS_getresbnd), 16.5, 1e-2);
    const Reals x = point_of(res);
    EXPECT_EQ(x[0], 3.0);
    EXPECT_EQ(x[1], 0.0);
    EXPECT_NEAR(x[2], 1.5, kNear);
    EXPECT_EQ(BIYOS_getnresnode(res), nodes);
    EXPECT_GT(solutions, 0);
    EXPECT_EQ(BIYOS_freeres(res), BIYOS_OK);
}

TEST_F(IntegerTest, Fit)
{
    EXPECT_EQ(fit_under(3e-4 + 5e-7), BIYOS_FIT_EXACT);
    EXPECT_EQ(fit_under(3e-4 - 5e-7), BIYOS_FIT_TOL);
}

TEST_F(IntegerTest, NodeLimit)
{
    build(model.get(), -BIYOS_INF, 21.0);
    ASSERT_EQ(BIYOS_setmdlintopt(model.get(), BIYOS_OPT_MAXNODES, 1), BIYOS_OK);
    BIYOS_result *res = solved(model.get());
    EXPECT_EQ(BIYOS_getrestrm(res), BIYOS_TRM_NODELIM);
    EXPECT_EQ(BIYOS_getnresnode(res), 1);
    EXPECT_GE(number_of(res, BIYOS_getresbnd), 16.5);
    EXPECT_LT(number_of(res, BIYOS_getresbnd), BIYOS_INF);
    EXPECT_EQ(BIYOS_freeres(res), BIYOS_OK);
}

TEST_F(IntegerTest, Infeasible)
{
    const Model split{env};
    build(split.get(), 20.5, 21.5);
    const BIYOS_index last = 2;
    const double zero = 0.0;
    ASSERT_EQ(BIYOS_setvarbndsp(split.get(), 1, &last, &zero, &zero), BIYOS_OK);
    ASSERT_EQ(BIYOS_setmdlboolopt(split.get(), BIYOS_OPT_PROPTIGHTEN, 0), BIYOS_OK);
    expect_empty(split.get());
}

TEST_F(IntegerTest, Fractional)
{
    build(model.get(), -BIYOS_INF, 21.0);
    const BIYOS_index first = 0;
    const double lower = 0.2;
    const double upper = 0.8;
    ASSERT_EQ(BIYOS_setvarbndsp(model.get(), 1, &first, &lower, &upper), BIYOS_OK);
    ASSERT_EQ(BIYOS_setmdlboolopt(model.get(), BIYOS_OPT_PROPTIGHTEN, 0), BIYOS_OK);
    for (const BIYOS_int presolve : {0, 1})
    {
        ASSERT_EQ(BIYOS_setmdlboolopt(model.get(), BIYOS_OPT_PRESOLVE, presolve), BIYOS_OK);
        expect_empty(model.get());
    }
}
