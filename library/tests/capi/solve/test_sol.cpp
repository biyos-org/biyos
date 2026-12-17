#include "biyos/biyos.h"
#include "handles.hpp"
#include "solved.hpp"
#include "temp.hpp"

#include <gtest/gtest.h>

#include <fstream>
#include <string>
#include <string_view>
#include <vector>

namespace
{

using biyos::test::Env;
using biyos::test::Model;
using biyos::test::solved;
using biyos::test::temp_path;

constexpr double kNear = 1e-6;
constexpr std::size_t kDual = 11;
constexpr std::size_t kPrimal = 12;
constexpr BIYOS_int kSeed = 7;

constexpr std::string_view kNlFile = R"(g3 0 1 0
 1 1 1 0 0
 0 0
 0 0
 0 0 0
 0 0 0 1
 0 0 0 0 0
 1 1
 0 0
 0 0 0 0 0
C0
n0
O0 0
n0
r
2 1
b
3
k0
J0 1
0 1
G0 1
0 2
)";

struct Lp
{
    BIYOS_int sense;
    double coefficient;
    double lower;
    double upper;
};

constexpr Lp kMinimum{.sense = BIYOS_OBJSENSE_MIN,
                      .coefficient = 2.0,
                      .lower = 1.0,
                      .upper = BIYOS_INF};
constexpr std::string_view kOtherModel = "invalid argument: result: comes from another model";
constexpr std::string_view kChanged = "invalid argument: result: predates a change to the model";

void ignore(const BIYOS_event *, void *) {}

void build(BIYOS_model *mdl, const Lp &lp)
{
    ASSERT_EQ(BIYOS_addvar(mdl, 1, nullptr, nullptr, nullptr, nullptr), BIYOS_OK);
    ASSERT_EQ(BIYOS_addfun(mdl, 2, nullptr), BIYOS_OK);
    const BIYOS_index fun[] = {0, 1};
    const BIYOS_index var[] = {0, 0};
    const double coef[] = {lp.coefficient, 1.0};
    ASSERT_EQ(BIYOS_addlinterm(mdl, 2, fun, var, coef), BIYOS_OK);
    const BIYOS_index row[] = {1};
    ASSERT_EQ(BIYOS_addcon(mdl, 1, row, &lp.lower, &lp.upper, nullptr), BIYOS_OK);
    const BIYOS_index objective[] = {0};
    const BIYOS_int prio[] = {0};
    const double weight[] = {1.0};
    const BIYOS_status status = BIYOS_addobj(mdl, 1, objective, &lp.sense, prio, weight, nullptr);
    ASSERT_EQ(status, BIYOS_OK);
}

std::vector<std::string> lines_of(const std::string &path)
{
    std::ifstream input(path);
    std::vector<std::string> lines;
    for (std::string line; std::getline(input, line);)
    {
        lines.push_back(line);
    }
    return lines;
}

std::vector<std::string> written(const Lp &lp)
{
    const Env env;
    const Model model(env);
    build(model.get(), lp);
    BIYOS_result *res = solved(model.get());
    const std::string path = temp_path("biyos.sol");
    EXPECT_EQ(BIYOS_writesol(res, model.get(), path.c_str()), BIYOS_OK);
    EXPECT_EQ(BIYOS_freeres(res), BIYOS_OK);
    return lines_of(path);
}

void expect_dual(const Lp &lp, double primal, double dual)
{
    const std::vector<std::string> lines = written(lp);
    ASSERT_EQ(lines.size(), 14U);
    EXPECT_EQ(lines[1], "");
    EXPECT_EQ(lines[2], "Options");
    EXPECT_NEAR(std::stod(lines[kPrimal]), primal, kNear);
    EXPECT_NEAR(std::stod(lines[kDual]), dual, kNear);
    EXPECT_EQ(lines.back(), "objno 0 1");
}

class SolutionTest : public testing::Test
{
  protected:
    SolutionTest() : model_(env_)
    {
        build(model_.get(), kMinimum);
        res_ = solved(model_.get());
    }

    ~SolutionTest() override { BIYOS_freeres(res_); }

    Env env_;
    Model model_;
    BIYOS_result *res_ = nullptr;
    std::string path_ = temp_path("biyos.sol");
};

}

TEST(DualTest, Minimize)
{
    expect_dual(kMinimum, 1.0, 2.0);
}

TEST(DualTest, Maximize)
{
    expect_dual(
        {.sense = BIYOS_OBJSENSE_MAX, .coefficient = 3.0, .lower = -BIYOS_INF, .upper = 2.0},
        2.0,
        3.0);
}

TEST_F(SolutionTest, Null)
{
    EXPECT_EQ(BIYOS_writesol(nullptr, model_.get(), path_.c_str()), BIYOS_ERR_BADARG);
    EXPECT_EQ(BIYOS_writesol(res_, nullptr, path_.c_str()), BIYOS_ERR_BADARG);
    EXPECT_EQ(BIYOS_writesol(res_, model_.get(), nullptr), BIYOS_ERR_BADARG);
}

TEST_F(SolutionTest, OtherModel)
{
    const Model other(env_);
    EXPECT_EQ(BIYOS_writesol(res_, other.get(), path_.c_str()), BIYOS_ERR_BADARG);
    EXPECT_EQ(env_.message(), kOtherModel);
}

TEST_F(SolutionTest, SameSize)
{
    const Model other(env_);
    build(other.get(), kMinimum);
    EXPECT_EQ(BIYOS_writesol(res_, other.get(), path_.c_str()), BIYOS_ERR_BADARG);
    EXPECT_EQ(env_.message(), kOtherModel);
}

TEST_F(SolutionTest, Copy)
{
    const Model copy(env_, model_);
    EXPECT_EQ(BIYOS_writesol(res_, copy.get(), path_.c_str()), BIYOS_ERR_BADARG);
    EXPECT_EQ(env_.message(), kOtherModel);
}

TEST_F(SolutionTest, Term)
{
    const BIYOS_index fun[] = {1};
    const BIYOS_index var[] = {0};
    const double coef[] = {1.0};
    ASSERT_EQ(BIYOS_addlinterm(model_.get(), 1, fun, var, coef), BIYOS_OK);
    EXPECT_EQ(BIYOS_writesol(res_, model_.get(), path_.c_str()), BIYOS_ERR_BADARG);
    EXPECT_EQ(env_.message(), kChanged);
}

TEST_F(SolutionTest, Bound)
{
    const double lower = 2.0;
    const double upper = BIYOS_INF;
    ASSERT_EQ(BIYOS_setvarbndrg(model_.get(), 0, 1, &lower, &upper), BIYOS_OK);
    EXPECT_EQ(BIYOS_writesol(res_, model_.get(), path_.c_str()), BIYOS_ERR_BADARG);
    EXPECT_EQ(env_.message(), kChanged);
}

TEST_F(SolutionTest, Name)
{
    ASSERT_EQ(BIYOS_setmdlname(model_.get(), "lp"), BIYOS_OK);
    EXPECT_EQ(BIYOS_writesol(res_, model_.get(), path_.c_str()), BIYOS_ERR_BADARG);
    EXPECT_EQ(env_.message(), kChanged);
}

TEST_F(SolutionTest, Option)
{
    ASSERT_EQ(BIYOS_setmdlintopt(model_.get(), BIYOS_OPT_SEED, kSeed), BIYOS_OK);
    EXPECT_EQ(BIYOS_writesol(res_, model_.get(), path_.c_str()), BIYOS_ERR_BADARG);
    EXPECT_EQ(env_.message(), kChanged);
}

TEST_F(SolutionTest, Hook)
{
    BIYOS_index index = 0;
    const BIYOS_status added =
        BIYOS_addmdlhook(model_.get(), ignore, nullptr, BIYOS_EVTKND_MSG, BIYOS_EVTLVL_DBG, &index);
    ASSERT_EQ(added, BIYOS_OK);
    EXPECT_EQ(BIYOS_writesol(res_, model_.get(), path_.c_str()), BIYOS_ERR_BADARG);
    EXPECT_EQ(env_.message(), kChanged);
}

TEST_F(SolutionTest, Read)
{
    BIYOS_index n = 0;
    ASSERT_EQ(BIYOS_getnvar(model_.get(), &n), BIYOS_OK);
    const Model copy(env_, model_);
    BIYOS_int same = 0;
    ASSERT_EQ(BIYOS_cmpmdl(model_.get(), copy.get(), &same), BIYOS_OK);
    EXPECT_EQ(BIYOS_writesol(res_, model_.get(), path_.c_str()), BIYOS_OK);
}

TEST_F(SolutionTest, OtherEnvironment)
{
    const Env env;
    const Model copy(env, model_);
    EXPECT_EQ(BIYOS_writesol(res_, copy.get(), path_.c_str()), BIYOS_ERR_BADARG);
    EXPECT_EQ(env.message(), "invalid argument: result: belongs to another environment");
}

TEST_F(SolutionTest, Directory)
{
    const std::string path = testing::TempDir();
    EXPECT_EQ(BIYOS_writesol(res_, model_.get(), path.c_str()), BIYOS_ERR_FILEIO);
}

TEST(RefusalTest, Erf)
{
    const Env env;
    const Model model(env);
    build(model.get(), kMinimum);
    BIYOS_offset x = 0;
    ASSERT_EQ(BIYOS_addvarnode(model.get(), 0, &x), BIYOS_OK);
    BIYOS_offset erf = 0;
    ASSERT_EQ(BIYOS_addnode(model.get(), BIYOS_OP_ERF, 1, &x, nullptr, &erf), BIYOS_OK);
    const BIYOS_index fun[] = {1};
    ASSERT_EQ(BIYOS_attachexprsp(model.get(), 1, fun, &erf), BIYOS_OK);
    BIYOS_result *res = solved(model.get());
    const std::string path = temp_path("biyos.sol");
    EXPECT_EQ(BIYOS_writesol(res, model.get(), path.c_str()), BIYOS_ERR_NOTSUP);
    EXPECT_EQ(env.message(), "unsupported: function 1: NL cannot hold the operator erf");
    BIYOS_freeres(res);
}

TEST(RecordTest, EmptyDeletion)
{
    const Env env;
    const std::string path = temp_path("biyos.nl");
    std::ofstream(path) << kNlFile;
    BIYOS_model *mdl = nullptr;
    ASSERT_EQ(BIYOS_readmdl(env.get(), path.c_str(), BIYOS_FILEFMT_NL, &mdl), BIYOS_OK);
    EXPECT_EQ(BIYOS_delvarrg(mdl, 0, 0, nullptr), BIYOS_OK);
    BIYOS_result *res = solved(mdl);
    const std::string sol = temp_path("biyos.sol");
    EXPECT_EQ(BIYOS_writesol(res, mdl, sol.c_str()), BIYOS_OK);
    const std::vector<std::string> lines = lines_of(sol);
    ASSERT_GT(lines.size(), 4U);
    EXPECT_EQ(lines[4], "0");
    BIYOS_freeres(res);
    BIYOS_freemdl(mdl);
}
