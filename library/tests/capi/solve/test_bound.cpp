#include "biyos/biyos.h"
#include "handles.hpp"
#include "solved.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <vector>

namespace
{

using biyos::test::Env;
using biyos::test::Model;
using biyos::test::solved;
using Reals = std::vector<double>;
using Indices = std::vector<BIYOS_index>;
using Kinds = std::vector<BIYOS_int>;

constexpr double kNear = 1e-9;
constexpr double kUnset = 9.0;
constexpr double kNone = -BIYOS_INF;

struct Variables
{
    Kinds kinds;
    Reals lower;
    Reals upper;
};

struct Terms
{
    Indices functions;
    Indices variables;
    Reals coefficients;
};

struct Rows
{
    Reals lower;
    Reals upper;
};

const Variables kSquare{
    .kinds = {BIYOS_VARKND_CONT, BIYOS_VARKND_CONT},
    .lower = {1.0, 1.0},
    .upper = {5.5, 5.5},
};
const Terms kCircles{
    .functions = {0, 1, 1, 2, 2},
    .variables = {0, 0, 1, 0, 1},
    .coefficients = {1.0, 4.0, 8.0, -6.0, -6.0},
};
const Terms kSquares{
    .functions = {1, 1, 2, 2},
    .variables = {0, 1, 0, 1},
    .coefficients = {-1.0, -1.0, 1.0, 1.0},
};
const Variables kDescending{
    .kinds = {BIYOS_VARKND_INT, BIYOS_VARKND_CONT},
    .lower = {-6.0, 1.0},
    .upper = {-1.0, 2.5},
};
const Terms kDifference{
    .functions = {0, 0},
    .variables = {0, 1},
    .coefficients = {-1.0, 1.0},
};
const Variables kPair{
    .kinds = {BIYOS_VARKND_INT, BIYOS_VARKND_CONT},
    .lower = {0.0, 0.0},
    .upper = {3.0, 3.0},
};
const Terms kSum{
    .functions = {0, 0, 1},
    .variables = {0, 1, 1},
    .coefficients = {-1.0, -1.0, 1.0},
};
const Variables kCube{
    .kinds = {BIYOS_VARKND_INT, BIYOS_VARKND_CONT, BIYOS_VARKND_CONT},
    .lower = {0.0, 0.0, 0.0},
    .upper = {3.0, 3.0, 3.0},
};
const Terms kConflict{
    .functions = {0, 2, 2, 3, 3, 3},
    .variables = {0, 0, 1, 0, 1, 2},
    .coefficients = {1.0, 1.0, 1.0, 0.5, 1.0, 1.0},
};

class BoundTest : public testing::Test
{
  protected:
    void add(const Variables &variables, const Terms &terms, const Rows &rows) const
    {
        const auto n = static_cast<BIYOS_index>(variables.kinds.size());
        const auto m = static_cast<BIYOS_index>(rows.lower.size());
        const auto nnz = static_cast<BIYOS_offset>(terms.functions.size());
        ASSERT_EQ(BIYOS_addvar(model.get(),
                               n,
                               variables.kinds.data(),
                               variables.lower.data(),
                               variables.upper.data(),
                               nullptr),
                  BIYOS_OK);
        ASSERT_EQ(BIYOS_addfun(model.get(), m + 1, nullptr), BIYOS_OK);
        ASSERT_EQ(BIYOS_addlinterm(model.get(),
                                   nnz,
                                   terms.functions.data(),
                                   terms.variables.data(),
                                   terms.coefficients.data()),
                  BIYOS_OK);
        constrain(rows);
    }

    void add_squares(const Terms &terms) const
    {
        ASSERT_EQ(BIYOS_addquadterm(model.get(),
                                    static_cast<BIYOS_offset>(terms.functions.size()),
                                    terms.functions.data(),
                                    terms.variables.data(),
                                    terms.variables.data(),
                                    terms.coefficients.data()),
                  BIYOS_OK);
    }

    void add_exponential(BIYOS_index function, BIYOS_index variable) const
    {
        BIYOS_offset argument = 0;
        BIYOS_offset node = 0;
        ASSERT_EQ(BIYOS_addvarnode(model.get(), variable, &argument), BIYOS_OK);
        ASSERT_EQ(BIYOS_addnode(model.get(), BIYOS_OP_EXP, 1, &argument, nullptr, &node), BIYOS_OK);
        ASSERT_EQ(BIYOS_attachexprsp(model.get(), 1, &function, &node), BIYOS_OK);
    }

    void tolerate(double absolute, double relative) const
    {
        ASSERT_EQ(BIYOS_setenvdblopt(env.get(), BIYOS_OPT_FEASTOLABS, absolute), BIYOS_OK);
        ASSERT_EQ(BIYOS_setenvdblopt(env.get(), BIYOS_OPT_FEASTOLREL, relative), BIYOS_OK);
    }

    double bound_of(BIYOS_int termination, BIYOS_int claim) const
    {
        double bound = kUnset;
        BIYOS_result *res = solved(model.get());
        EXPECT_EQ(BIYOS_getrestrm(res), termination);
        EXPECT_EQ(BIYOS_getresclm(res), claim);
        EXPECT_EQ(BIYOS_getresbnd(res, &bound), BIYOS_OK);
        EXPECT_EQ(BIYOS_freeres(res), BIYOS_OK);
        return bound;
    }

    Env env;
    Model model{env};

  private:
    void constrain(const Rows &rows) const
    {
        Indices functions;
        for (std::size_t i = 0; i < rows.lower.size(); ++i)
        {
            functions.push_back(static_cast<BIYOS_index>(i + 1));
        }
        const auto m = static_cast<BIYOS_index>(functions.size());
        const BIYOS_index objective = 0;
        ASSERT_EQ(BIYOS_addcon(model.get(),
                               m,
                               functions.data(),
                               rows.lower.data(),
                               rows.upper.data(),
                               nullptr),
                  BIYOS_OK);
        ASSERT_EQ(BIYOS_addobj(model.get(), 1, &objective, nullptr, nullptr, nullptr, nullptr),
                  BIYOS_OK);
    }
};

}

TEST_F(BoundTest, Refused)
{
    add(kSquare, kCircles, {.lower = {kNone, kNone}, .upper = {16.0, -14.0}});
    add_squares(kSquares);
    EXPECT_NEAR(bound_of(BIYOS_TRM_LOCAL, BIYOS_CLM_LOCAL), 1.0, kNear);
}

TEST_F(BoundTest, Strict)
{
    add(kDescending, kDifference, {.lower = {kNone}, .upper = {1.0}});
    add_exponential(1, 0);
    for (const double relative : {1e-9, 0.0})
    {
        SCOPED_TRACE(relative);
        tolerate(0.0, relative);
        EXPECT_NEAR(bound_of(BIYOS_TRM_OPTIMAL, BIYOS_CLM_GLOBAL), 2.0, kNear);
    }
}

TEST_F(BoundTest, Capped)
{
    add(kPair, kSum, {.lower = {kNone}, .upper = {8.0}});
    add_exponential(1, 0);
    tolerate(0.0, 0.0);
    EXPECT_NEAR(bound_of(BIYOS_TRM_OPTIMAL, BIYOS_CLM_GLOBAL), -4.0, kNear);
}

TEST_F(BoundTest, Exponential)
{
    add(kDescending, kDifference, {.lower = {kNone}, .upper = {1.0}});
    add_exponential(1, 0);
    EXPECT_NEAR(bound_of(BIYOS_TRM_OPTIMAL, BIYOS_CLM_GLOBAL), 2.0, kNear);
}

TEST_F(BoundTest, Infeasible)
{
    ASSERT_EQ(BIYOS_setmdlboolopt(model.get(), BIYOS_OPT_PROPTIGHTEN, 0), BIYOS_OK);
    add(kCube, kConflict, {.lower = {kNone, 4.5, kNone}, .upper = {9.0, BIYOS_INF, 1.0}});
    add_exponential(1, 0);
    EXPECT_EQ(bound_of(BIYOS_TRM_INFEAS, BIYOS_CLM_GLOBAL), BIYOS_INF);
}
