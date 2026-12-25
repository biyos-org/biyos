#include "biyos/biyos.h"
#include "handles.hpp"
#include "script.hpp"
#include "solved.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <string>
#include <vector>

namespace
{

using biyos::test::Env;
using biyos::test::kUser;
using biyos::test::last_message;
using biyos::test::Model;
using biyos::test::Script;
using biyos::test::scripted_table;
using biyos::test::solved;
using Reals = std::vector<double>;
using Indices = std::vector<BIYOS_index>;
using Lines = std::vector<std::string>;

constexpr double kNear = 1e-5;
constexpr double kUnset = 9.0;
constexpr const char *kPinned = "singleton: removed 1, tightened 0, pinned 1";
constexpr const char *kRefused =
    "unsupported: variable 1: the interior point cannot solve a semi-continuous variable";

const Reals kPrimal{1.5, 0.0, 1.0, 0.5};
const Reals kRows{-1.5, 1.5};
const Reals kBounds{0.0, 2.0, 1.5, 0.0};

void add_variables(BIYOS_model *mdl, BIYOS_int kind)
{
    std::vector<BIYOS_int> kinds(4, BIYOS_VARKND_CONT);
    kinds[1] = kind;
    const Reals lower{-BIYOS_INF, 0.0, 1.0, -5.0};
    const Reals upper{BIYOS_INF, 5.0, 1.0, 5.0};
    const BIYOS_status status =
        BIYOS_addvar(mdl, 4, kinds.data(), lower.data(), upper.data(), nullptr);
    ASSERT_EQ(status, BIYOS_OK);
}

void add_functions(BIYOS_model *mdl)
{
    ASSERT_EQ(BIYOS_addfun(mdl, 3, nullptr), BIYOS_OK);
    const Reals constant{9.0};
    ASSERT_EQ(BIYOS_addcstrg(mdl, 0, 1, constant.data()), BIYOS_OK);
    const Indices fun{0, 0, 0, 1, 1, 2, 2};
    const Indices var{0, 1, 3, 0, 3, 0, 3};
    const Reals coef{-4.0, 2.0, -4.0, 1.0, 1.0, 1.0, -1.0};
    ASSERT_EQ(BIYOS_addlinterm(mdl, 7, fun.data(), var.data(), coef.data()), BIYOS_OK);
    const Indices owner{0, 0, 0, 0};
    const Indices first{0, 1, 3, 0};
    const Indices second{0, 1, 3, 2};
    const Reals ones{1.0, 1.0, 1.0, 1.0};
    const BIYOS_status status =
        BIYOS_addquadterm(mdl, 4, owner.data(), first.data(), second.data(), ones.data());
    ASSERT_EQ(status, BIYOS_OK);
}

void add_rows(BIYOS_model *mdl)
{
    const Indices fun{1, 2};
    const Reals lower{2.0, 1.0};
    const Reals upper{2.0, BIYOS_INF};
    ASSERT_EQ(BIYOS_addcon(mdl, 2, fun.data(), lower.data(), upper.data(), nullptr), BIYOS_OK);
    const Indices objective{0};
    const std::vector<BIYOS_int> sense{BIYOS_OBJSENSE_MIN};
    const std::vector<BIYOS_int> prio{0};
    const Reals coef{1.0};
    const BIYOS_status status =
        BIYOS_addobj(mdl, 1, objective.data(), sense.data(), prio.data(), coef.data(), nullptr);
    ASSERT_EQ(status, BIYOS_OK);
}

void build(BIYOS_model *mdl, BIYOS_int kind = BIYOS_VARKND_CONT)
{
    add_variables(mdl, kind);
    add_functions(mdl);
    add_rows(mdl);
}

void expect_near(const Reals &found, const Reals &expected, const char *what)
{
    ASSERT_EQ(found.size(), expected.size()) << what;
    for (std::size_t i = 0; i < found.size(); ++i)
    {
        EXPECT_NEAR(found[i], expected[i], kNear) << what << " " << i;
    }
}

double objective_of(const BIYOS_result *res)
{
    double value = 0.0;
    EXPECT_EQ(BIYOS_getresobj(res, &value), BIYOS_OK);
    return value;
}

void expect_statuses(const BIYOS_result *res)
{
    EXPECT_EQ(BIYOS_getrestrm(res), BIYOS_TRM_LOCAL);
    EXPECT_EQ(BIYOS_getresprim(res), BIYOS_RES_FEAS);
    EXPECT_EQ(BIYOS_getresdual(res), BIYOS_RES_FEAS);
    EXPECT_EQ(BIYOS_getresclm(res), BIYOS_CLM_LOCAL);
    EXPECT_EQ(BIYOS_getresfit(res), BIYOS_FIT_NONE);
}

void expect_ranges(const BIYOS_result *res)
{
    Reals x(4, kUnset);
    Reals rows(2, kUnset);
    Reals bounds(4, kUnset);
    EXPECT_EQ(BIYOS_getresxrg(res, 0, 4, x.data()), BIYOS_OK);
    EXPECT_EQ(BIYOS_getresconmulrg(res, 0, 2, rows.data()), BIYOS_OK);
    EXPECT_EQ(BIYOS_getresvarmulrg(res, 0, 4, bounds.data()), BIYOS_OK);
    expect_near(x, kPrimal, "x");
    expect_near(rows, kRows, "row");
    expect_near(bounds, kBounds, "bound");
}

void expect_optimum(const BIYOS_result *res)
{
    expect_statuses(res);
    expect_ranges(res);
    EXPECT_NEAR(objective_of(res), 5.0, kNear);
}

void nested_solve(const BIYOS_event *, void *data)
{
    auto *mdl = static_cast<BIYOS_model *>(data);
    BIYOS_result *res = nullptr;
    EXPECT_EQ(BIYOS_solve(mdl, &res), BIYOS_ERR_BADARG);
    EXPECT_EQ(res, nullptr);
}

BIYOS_status add_one(BIYOS_model *mdl)
{
    return BIYOS_addvar(mdl, 1, nullptr, nullptr, nullptr, nullptr);
}

struct Inside
{
    BIYOS_model *model;
    BIYOS_env *env;
    bool done;
};

int changing(const BIYOS_cbreq *req, double *f, void *data)
{
    auto &inside = *static_cast<Inside *>(data);
    if (!inside.done)
    {
        inside.done = true;
        EXPECT_EQ(add_one(inside.model), BIYOS_ERR_BUSY);
        EXPECT_STREQ(last_message(inside.env), "busy: model: is running a callback");
    }
    f[0] = req->x[0] * req->x[0];
    return 0;
}

int slope(const BIYOS_cbreq *req, double *g, void *)
{
    g[0] = 2.0 * req->x[0];
    return 0;
}

void add_callback(BIYOS_model *mdl, Inside &inside)
{
    const BIYOS_index fun = 3;
    const BIYOS_index var = 0;
    const double upper = 4.0;
    BIYOS_index cb = -1;
    ASSERT_EQ(BIYOS_addfun(mdl, 1, nullptr), BIYOS_OK);
    ASSERT_EQ(BIYOS_addcb(mdl, 1, &fun, 1, &var, &inside, &cb), BIYOS_OK);
    ASSERT_EQ(BIYOS_setcbf(mdl, cb, changing), BIYOS_OK);
    ASSERT_EQ(BIYOS_setcbg(mdl, cb, 1, &fun, &var, slope), BIYOS_OK);
    ASSERT_EQ(BIYOS_addcon(mdl, 1, &fun, nullptr, &upper, nullptr), BIYOS_OK);
}

void build_maximised(BIYOS_model *mdl)
{
    const BIYOS_int kind = BIYOS_VARKND_CONT;
    const double lower = 0.0;
    const double upper = 1.0;
    ASSERT_EQ(BIYOS_addvar(mdl, 1, &kind, &lower, &upper, nullptr), BIYOS_OK);
    ASSERT_EQ(BIYOS_addfun(mdl, 1, nullptr), BIYOS_OK);
    const BIYOS_index fun = 0;
    const BIYOS_index var = 0;
    const double coef = 1.0;
    ASSERT_EQ(BIYOS_addlinterm(mdl, 1, &fun, &var, &coef), BIYOS_OK);
    const BIYOS_int sense = BIYOS_OBJSENSE_MAX;
    const BIYOS_int prio = 0;
    const double weight = 1.0;
    const BIYOS_status status = BIYOS_addobj(mdl, 1, &fun, &sense, &prio, &weight, nullptr);
    ASSERT_EQ(status, BIYOS_OK);
}

void build_squares(BIYOS_model *mdl)
{
    const Reals lower{-1.0, -1.0};
    const Reals upper{1.0, 1.0};
    ASSERT_EQ(BIYOS_addvar(mdl, 2, nullptr, lower.data(), upper.data(), nullptr), BIYOS_OK);
    ASSERT_EQ(BIYOS_addfun(mdl, 2, nullptr), BIYOS_OK);
    const Indices bowl{0, 0};
    const Indices line{1, 1};
    const Indices var{0, 1};
    const Reals ones{1.0, 1.0};
    const BIYOS_status status =
        BIYOS_addquadterm(mdl, 2, bowl.data(), var.data(), var.data(), ones.data());
    ASSERT_EQ(status, BIYOS_OK);
    ASSERT_EQ(BIYOS_addlinterm(mdl, 2, line.data(), var.data(), ones.data()), BIYOS_OK);
    ASSERT_EQ(BIYOS_addcon(mdl, 1, line.data(), ones.data(), nullptr, nullptr), BIYOS_OK);
    ASSERT_EQ(BIYOS_addobj(mdl, 1, bowl.data(), nullptr, nullptr, nullptr, nullptr), BIYOS_OK);
}

void add_row(BIYOS_model *mdl, double lower, double upper)
{
    const BIYOS_index fun = 0;
    ASSERT_EQ(BIYOS_addcon(mdl, 1, &fun, &lower, &upper, nullptr), BIYOS_OK);
}

void build_infeasible(BIYOS_model *mdl)
{
    build_maximised(mdl);
    add_row(mdl, 2.0, 3.0);
}

void method_only(BIYOS_model *mdl)
{
    ASSERT_EQ(BIYOS_setmdlboolopt(mdl, BIYOS_OPT_PRESOLVE, 0), BIYOS_OK);
    ASSERT_EQ(BIYOS_setmdlboolopt(mdl, BIYOS_OPT_PROPTIGHTEN, 0), BIYOS_OK);
}

double bound_of(const BIYOS_result *res)
{
    double value = 0.0;
    EXPECT_EQ(BIYOS_getresbnd(res, &value), BIYOS_OK);
    EXPECT_EQ(BIYOS_getnresnode(res), 0);
    return value;
}

void keep_line(const BIYOS_event *evt, void *data)
{
    const std::string line = std::string(BIYOS_getevtmod(evt)) + "/" + BIYOS_getevttext(evt);
    static_cast<Lines *>(data)->push_back(line);
}

class ResultTest : public testing::Test
{
  protected:
    void SetUp() override { build(model.get()); }

    void expect_invalid(BIYOS_status status, const std::string &message) const
    {
        EXPECT_EQ(status, BIYOS_ERR_BADARG);
        EXPECT_EQ(env.message(), "invalid argument: " + message);
    }

    Env env;
    Model model{env};
};

TEST_F(ResultTest, Optimum)
{
    BIYOS_result *res = solved(model.get());
    expect_optimum(res);
    EXPECT_EQ(BIYOS_freeres(res), BIYOS_OK);
}

TEST_F(ResultTest, Unproved)
{
    BIYOS_result *res = solved(model.get());
    EXPECT_EQ(bound_of(res), -BIYOS_INF);
    EXPECT_EQ(BIYOS_freeres(res), BIYOS_OK);
}

TEST_F(ResultTest, Maximised)
{
    const Model maximised{env};
    build_maximised(maximised.get());
    BIYOS_result *res = solved(maximised.get());
    EXPECT_NEAR(objective_of(res), 1.0, kNear);
    EXPECT_NEAR(bound_of(res), 1.0, kNear);
    EXPECT_EQ(BIYOS_freeres(res), BIYOS_OK);
}

TEST_F(ResultTest, Squares)
{
    ASSERT_EQ(BIYOS_setenvstropt(env.get(), BIYOS_OPT_LALDL, "lapack"), BIYOS_OK);
    ASSERT_EQ(BIYOS_setenvdblopt(env.get(), BIYOS_OPT_GAPTOLREL, kNear), BIYOS_OK);
    const Model squares{env};
    build_squares(squares.get());
    BIYOS_result *res = solved(squares.get());
    EXPECT_EQ(BIYOS_getrestrm(res), BIYOS_TRM_OPTIMAL);
    EXPECT_EQ(BIYOS_getresclm(res), BIYOS_CLM_GLOBAL);
    EXPECT_NEAR(objective_of(res), 0.5, kNear);
    EXPECT_NEAR(bound_of(res), 0.5, kNear);
    EXPECT_EQ(BIYOS_freeres(res), BIYOS_OK);
}

TEST_F(ResultTest, Limited)
{
    ASSERT_EQ(BIYOS_setmdlintopt(model.get(), BIYOS_OPT_MAXITER, 1), BIYOS_OK);
    BIYOS_result *res = solved(model.get());
    EXPECT_EQ(BIYOS_getrestrm(res), BIYOS_TRM_ITERLIM);
    EXPECT_EQ(bound_of(res), -BIYOS_INF);
    EXPECT_EQ(BIYOS_freeres(res), BIYOS_OK);
}

TEST_F(ResultTest, Infeasible)
{
    const Model infeasible{env};
    build_infeasible(infeasible.get());
    method_only(infeasible.get());
    BIYOS_result *res = solved(infeasible.get());
    EXPECT_EQ(BIYOS_getrestrm(res), BIYOS_TRM_LOCINFEAS);
    EXPECT_EQ(bound_of(res), BIYOS_INF);
    EXPECT_EQ(BIYOS_freeres(res), BIYOS_OK);
}

TEST_F(ResultTest, Refuted)
{
    const Model infeasible{env};
    build_infeasible(infeasible.get());
    BIYOS_result *res = solved(infeasible.get());
    EXPECT_EQ(BIYOS_getrestrm(res), BIYOS_TRM_INFEAS);
    EXPECT_EQ(bound_of(res), -BIYOS_INF);
    EXPECT_EQ(BIYOS_freeres(res), BIYOS_OK);
}

TEST_F(ResultTest, Presolved)
{
    const Model pinned{env};
    build_maximised(pinned.get());
    add_row(pinned.get(), 0.5, 0.5);
    Lines lines;
    BIYOS_index id = -1;
    const BIYOS_status added =
        BIYOS_addmdlhook(pinned.get(), keep_line, &lines, BIYOS_EVTKND_MSG, BIYOS_EVTLVL_INFO, &id);
    ASSERT_EQ(added, BIYOS_OK);
    BIYOS_result *res = solved(pinned.get());
    ASSERT_EQ(lines.size(), 1U);
    EXPECT_NE(lines[0].find(kPinned), std::string::npos) << lines[0];
    EXPECT_NEAR(objective_of(res), 0.5, kNear);
    EXPECT_NEAR(bound_of(res), 0.5, kNear);
    EXPECT_EQ(BIYOS_freeres(res), BIYOS_OK);
}

TEST_F(ResultTest, Multifrontal)
{
    ASSERT_EQ(BIYOS_setenvstropt(env.get(), BIYOS_OPT_LALDL, "multifrontal"), BIYOS_OK);
    BIYOS_result *res = solved(model.get());
    expect_optimum(res);
    EXPECT_EQ(BIYOS_freeres(res), BIYOS_OK);
}

TEST_F(ResultTest, Listed)
{
    BIYOS_result *res = solved(model.get());
    const Indices var{2, 1, 2};
    const Indices con{1};
    Reals x(3, kUnset);
    Reals rows(1, kUnset);
    Reals bounds(3, kUnset);
    EXPECT_EQ(BIYOS_getresxsp(res, 3, var.data(), x.data()), BIYOS_OK);
    EXPECT_EQ(BIYOS_getresconmulsp(res, 1, con.data(), rows.data()), BIYOS_OK);
    EXPECT_EQ(BIYOS_getresvarmulsp(res, 3, var.data(), bounds.data()), BIYOS_OK);
    expect_near(x, {1.0, 0.0, 1.0}, "x");
    expect_near(rows, {1.5}, "row");
    expect_near(bounds, {1.5, 2.0, 1.5}, "bound");
    EXPECT_EQ(BIYOS_freeres(res), BIYOS_OK);
}

TEST_F(ResultTest, Empty)
{
    BIYOS_result *res = solved(model.get());
    EXPECT_EQ(BIYOS_getresxrg(res, 2, 2, nullptr), BIYOS_OK);
    EXPECT_EQ(BIYOS_getresconmulsp(res, 0, nullptr, nullptr), BIYOS_OK);
    EXPECT_EQ(BIYOS_freeres(res), BIYOS_OK);
}

TEST_F(ResultTest, Outlives)
{
    BIYOS_model *mdl = nullptr;
    ASSERT_EQ(BIYOS_newmdl(env.get(), &mdl), BIYOS_OK);
    build(mdl);
    BIYOS_result *res = solved(mdl);
    EXPECT_EQ(BIYOS_freemdl(mdl), BIYOS_OK);
    expect_optimum(res);
    EXPECT_EQ(BIYOS_freeres(res), BIYOS_OK);
}

TEST_F(ResultTest, Unchanged)
{
    BIYOS_result *first = solved(model.get());
    const Reals constant{10.0};
    ASSERT_EQ(BIYOS_setcstrg(model.get(), 0, 1, constant.data()), BIYOS_OK);
    BIYOS_result *second = solved(model.get());
    expect_optimum(first);
    EXPECT_NEAR(objective_of(second), 6.0, kNear);
    EXPECT_EQ(BIYOS_freeres(first), BIYOS_OK);
    EXPECT_EQ(BIYOS_freeres(second), BIYOS_OK);
}

TEST_F(ResultTest, Arguments)
{
    BIYOS_result *res = solved(model.get());
    Reals values(5, kUnset);
    const Indices outside{4};
    expect_invalid(BIYOS_getresxrg(res, 0, 5, values.data()), "variable 4: unknown");
    expect_invalid(BIYOS_getresconmulrg(res, 0, 3, values.data()), "constraint 2: unknown");
    expect_invalid(BIYOS_getresconmulrg(res, 1, 0, values.data()),
                   "argument 'end': 0 is below 'beg' 1");
    expect_invalid(BIYOS_getresvarmulsp(res, 1, outside.data(), values.data()),
                   "variable 4: unknown");
    expect_invalid(BIYOS_getresxsp(res, -1, outside.data(), values.data()),
                   "argument 'n': -1 is negative");
    expect_invalid(BIYOS_getresxrg(res, 0, 4, nullptr), "argument 'val': is null");
    expect_invalid(BIYOS_getresobj(res, nullptr), "argument 'val': is null");
    expect_invalid(BIYOS_getresbnd(res, nullptr), "argument 'val': is null");
    expect_invalid(BIYOS_solve(model.get(), nullptr), "argument 'res': is null");
    EXPECT_EQ(BIYOS_freeres(res), BIYOS_OK);
}

TEST_F(ResultTest, Null)
{
    double value = kUnset;
    EXPECT_EQ(BIYOS_getrestrm(nullptr), BIYOS_TRM_NONE);
    EXPECT_EQ(BIYOS_getresprim(nullptr), BIYOS_RES_NONE);
    EXPECT_EQ(BIYOS_getresdual(nullptr), BIYOS_RES_NONE);
    EXPECT_EQ(BIYOS_getresclm(nullptr), BIYOS_CLM_NONE);
    EXPECT_EQ(BIYOS_getresfit(nullptr), BIYOS_FIT_NONE);
    EXPECT_EQ(BIYOS_getresobj(nullptr, &value), BIYOS_ERR_BADARG);
    EXPECT_EQ(BIYOS_getresbnd(nullptr, &value), BIYOS_ERR_BADARG);
    EXPECT_EQ(BIYOS_getnresnode(nullptr), 0);
    EXPECT_EQ(BIYOS_getresxrg(nullptr, 0, 0, &value), BIYOS_ERR_BADARG);
    EXPECT_EQ(BIYOS_freeres(nullptr), BIYOS_OK);
    BIYOS_result *kept = solved(model.get());
    BIYOS_result *res = kept;
    EXPECT_EQ(BIYOS_solve(nullptr, &res), BIYOS_ERR_BADARG);
    EXPECT_EQ(res, nullptr);
    EXPECT_EQ(BIYOS_freeres(kept), BIYOS_OK);
}

TEST_F(ResultTest, Refused)
{
    Model mixed{env};
    build(mixed.get(), BIYOS_VARKND_SEMICONT);
    BIYOS_result *kept = solved(model.get());
    BIYOS_result *res = kept;
    EXPECT_EQ(BIYOS_solve(mixed.get(), &res), BIYOS_ERR_NOTSUP);
    EXPECT_EQ(res, nullptr);
    EXPECT_EQ(env.message(), kRefused);
    EXPECT_EQ(BIYOS_freeres(kept), BIYOS_OK);
}

TEST_F(ResultTest, NoBrick)
{
    const Model infeasible{env};
    build_infeasible(infeasible.get());
    ASSERT_EQ(BIYOS_setmdlstropt(infeasible.get(), BIYOS_OPT_IPMKKT, "nosuch"), BIYOS_OK);
    BIYOS_result *res = solved(infeasible.get());
    EXPECT_EQ(BIYOS_getrestrm(res), BIYOS_TRM_INFEAS);
    EXPECT_EQ(BIYOS_freeres(res), BIYOS_OK);
    method_only(infeasible.get());
    expect_invalid(BIYOS_solve(infeasible.get(), &res), "kkt brick 'nosuch': is not registered");
    EXPECT_EQ(res, nullptr);
}

TEST_F(ResultTest, Uncounted)
{
    Script script;
    const BIYOS_ldl table = scripted_table();
    ASSERT_EQ(BIYOS_addenvldl(env.get(), kUser, &table, &script), BIYOS_OK);
    ASSERT_EQ(BIYOS_setenvstropt(env.get(), BIYOS_OPT_LALDL, kUser), BIYOS_OK);
    ASSERT_EQ(BIYOS_setenvstropt(env.get(), BIYOS_OPT_IPMCORRECT, "inertia"), BIYOS_OK);
    BIYOS_result *res = nullptr;
    EXPECT_EQ(BIYOS_solve(model.get(), &res), BIYOS_ERR_NOTSUP);
    EXPECT_EQ(res, nullptr);
    EXPECT_EQ(env.message(),
              "unsupported: option 'ipm_correct': inertia needs a linear solver that counts its "
              "pivots exactly");
}

TEST_F(ResultTest, Delivering)
{
    BIYOS_index id = -1;
    BIYOS_model *mdl = model.get();
    const BIYOS_status added =
        BIYOS_addmdlhook(mdl, nested_solve, mdl, BIYOS_EVTKND_SPAN, BIYOS_EVTLVL_DBG, &id);
    ASSERT_EQ(added, BIYOS_OK);
    BIYOS_result *res = solved(mdl);
    expect_optimum(res);
    EXPECT_EQ(BIYOS_freeres(res), BIYOS_OK);
}

TEST_F(ResultTest, Inside)
{
    Inside inside{.model = model.get(), .env = env.get(), .done = false};
    add_callback(model.get(), inside);
    BIYOS_result *res = solved(model.get());
    EXPECT_TRUE(inside.done);
    expect_statuses(res);
    EXPECT_EQ(BIYOS_freeres(res), BIYOS_OK);
    EXPECT_EQ(add_one(model.get()), BIYOS_OK);
}

TEST_F(ResultTest, Span)
{
    Lines spans;
    BIYOS_index id = -1;
    const BIYOS_status added =
        BIYOS_addmdlhook(model.get(), keep_line, &spans, BIYOS_EVTKND_SPAN, BIYOS_EVTLVL_DBG, &id);
    ASSERT_EQ(added, BIYOS_OK);
    BIYOS_result *res = solved(model.get());
    EXPECT_EQ(std::count(spans.begin(), spans.end(), "solver/solve"), 2);
    EXPECT_EQ(BIYOS_freeres(res), BIYOS_OK);
}

TEST_F(ResultTest, FreeEnv)
{
    BIYOS_env *held = nullptr;
    BIYOS_model *mdl = nullptr;
    ASSERT_EQ(BIYOS_newenv(&held), BIYOS_OK);
    ASSERT_EQ(BIYOS_newmdl(held, &mdl), BIYOS_OK);
    build(mdl);
    BIYOS_result *res = solved(mdl);
    EXPECT_EQ(BIYOS_freemdl(mdl), BIYOS_OK);
    EXPECT_EQ(BIYOS_freeenv(held), BIYOS_ERR_BADARG);
    EXPECT_STREQ(last_message(held),
                 "invalid argument: environment: has a model, a result or a linear solver instance "
                 "that is not freed");
    EXPECT_EQ(BIYOS_freeres(res), BIYOS_OK);
    EXPECT_EQ(BIYOS_freeenv(held), BIYOS_OK);
}

}
