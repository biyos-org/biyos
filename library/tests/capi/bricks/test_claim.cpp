#include "handles.hpp"
#include "solved.hpp"
#include "wrapped.hpp"

#include "biyos/biyos.h"

#include <gtest/gtest.h>

#include <cstddef>
#include <vector>

namespace
{

using biyos::test::Env;
using biyos::test::Model;
using biyos::test::solved;
using biyos::test::wrapped_table;

using Indices = std::vector<BIYOS_index>;
using Reals = std::vector<double>;

constexpr const char *kLoose = "loose";
constexpr BIYOS_index kSize = 2;
constexpr double kError = 0x1p-30;

struct Loose
{
    BIYOS_int claim;
    BIYOS_index changed;
    void *inner = nullptr;
    std::size_t rows = 0;
};

Loose &loose(void *inst)
{
    return *static_cast<Loose *>(inst);
}

int analyse(BIYOS_index n,
            const BIYOS_offset *cnt,
            const BIYOS_index *row,
            const BIYOS_int *sign,
            const BIYOS_index *pair,
            const BIYOS_index *order,
            const BIYOS_real *scale,
            void *inst)
{
    loose(inst).rows = static_cast<std::size_t>(n);
    return wrapped_table().analyse(n, cnt, row, sign, pair, order, scale, loose(inst).inner);
}

int factor(const BIYOS_real *val, BIYOS_ldlrep *rep, void *inst)
{
    const int status = wrapped_table().factor(val, rep, loose(inst).inner);
    rep->clm = loose(inst).claim;
    rep->npert = loose(inst).changed;
    return status;
}

int solve(BIYOS_index nrhs, BIYOS_real *rhs, void *inst)
{
    const int status = wrapped_table().solve(nrhs, rhs, loose(inst).inner);
    for (std::size_t k = 0; k < loose(inst).rows * static_cast<std::size_t>(nrhs); ++k)
    {
        rhs[k] *= 1.0 + kError;
    }
    return status;
}

BIYOS_ldl loose_table()
{
    BIYOS_ldl table = wrapped_table();
    table.analyse = analyse;
    table.factor = factor;
    table.solve = solve;
    table.newinst = nullptr;
    table.freeinst = nullptr;
    table.improve = nullptr;
    return table;
}

void build(BIYOS_model *mdl)
{
    const Reals lower{0.0, 0.0};
    const Reals upper{10.0, 10.0};
    ASSERT_EQ(BIYOS_addvar(mdl, kSize, nullptr, lower.data(), upper.data(), nullptr), BIYOS_OK);
    ASSERT_EQ(BIYOS_addfun(mdl, 3, nullptr), BIYOS_OK);
    const Indices fun{0, 0, 1, 1, 2, 2};
    const Indices var{0, 1, 0, 1, 0, 1};
    const Reals coef{-2.0, -4.0, 1.0, 1.0, 1.0, -1.0};
    ASSERT_EQ(BIYOS_addlinterm(mdl, 6, fun.data(), var.data(), coef.data()), BIYOS_OK);
    const Indices owner{0, 0};
    const Indices square{0, 1};
    const Reals ones{1.0, 1.0};
    ASSERT_EQ(BIYOS_addquadterm(mdl, 2, owner.data(), square.data(), square.data(), ones.data()),
              BIYOS_OK);
    const Indices rows{1, 2};
    const Reals least{-BIYOS_INF, -5.0};
    const Reals most{2.0, BIYOS_INF};
    ASSERT_EQ(BIYOS_addcon(mdl, 2, rows.data(), least.data(), most.data(), nullptr), BIYOS_OK);
    const BIYOS_index objective = 0;
    const BIYOS_int sense = BIYOS_OBJSENSE_MIN;
    const BIYOS_int prio = 0;
    const double weight = 1.0;
    ASSERT_EQ(BIYOS_addobj(mdl, 1, &objective, &sense, &prio, &weight, nullptr), BIYOS_OK);
}

Reals solution(BIYOS_int claim, BIYOS_index changed)
{
    Loose brick{.claim = claim, .changed = changed};
    EXPECT_EQ(wrapped_table().newinst(nullptr, &brick.inner), 0);
    Reals found(2 * kSize);
    {
        const Env env;
        const BIYOS_ldl table = loose_table();
        EXPECT_EQ(BIYOS_addenvldl(env.get(), kLoose, &table, &brick), BIYOS_OK);
        EXPECT_EQ(BIYOS_setenvstropt(env.get(), BIYOS_OPT_LALDL, kLoose), BIYOS_OK);
        EXPECT_EQ(BIYOS_setenvstropt(env.get(), BIYOS_OPT_LAREFINE, "none"), BIYOS_OK);
        const Model model{env};
        build(model.get());
        BIYOS_result *res = solved(model.get());
        EXPECT_EQ(BIYOS_getrestrm(res), BIYOS_TRM_OPTIMAL);
        EXPECT_EQ(BIYOS_getresxrg(res, 0, kSize, found.data()), BIYOS_OK);
        EXPECT_EQ(BIYOS_getresconmulrg(res, 0, kSize, found.data() + kSize), BIYOS_OK);
        EXPECT_EQ(BIYOS_freeres(res), BIYOS_OK);
    }
    wrapped_table().freeinst(brick.inner);
    return found;
}

}

TEST(FactorClaimTest, Unchanged)
{
    const Reals exact = solution(BIYOS_LDLCLM_EXACT, 0);
    EXPECT_EQ(solution(BIYOS_LDLCLM_NEAR, 0), exact);
    EXPECT_NE(solution(BIYOS_LDLCLM_NEAR, 1), exact);
}
