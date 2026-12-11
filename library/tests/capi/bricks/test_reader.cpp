#include "handles.hpp"
#include "solutions.hpp"
#include "systems.hpp"

#include "biyos/biyos.h"
#include "core/env/env.hpp"
#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/options/lookup.hpp"
#include "linalg/sparse/block.hpp"
#include "linalg/sparse/matrix.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

namespace
{

using biyos::Lookup;
using biyos::Real;
using biyos::to_size;
using biyos::Tolerances;
using biyos::linalg::Block;
using biyos::linalg::Matrix;
using biyos::test::applied;
using biyos::test::dependent;
using biyos::test::Env;
using biyos::test::expect_close;
using biyos::test::indefinite;
using biyos::test::kSides;
using biyos::test::kSizes;
using biyos::test::sides;
using biyos::test::System;

constexpr std::uint64_t kSeeds = 3;
constexpr BIYOS_mask kSerial = BIYOS_LDLFLG_INRT | BIYOS_LDLFLG_REENT | BIYOS_LDLFLG_DET;

struct Sparse
{
    BIYOS_index n;
    std::vector<BIYOS_offset> cnt;
    std::vector<BIYOS_index> row;
    std::vector<BIYOS_real> val;
};

Sparse sparse_of(const Matrix &matrix)
{
    const auto starts = matrix.pattern().starts();
    Sparse sparse{.n = matrix.pattern().size(),
                  .cnt = {},
                  .row = {matrix.pattern().rows().begin(), matrix.pattern().rows().end()},
                  .val = {matrix.values().begin(), matrix.values().end()}};
    for (std::size_t j = 0; j + 1 < starts.size(); ++j)
    {
        sparse.cnt.push_back(starts[j + 1] - starts[j]);
    }
    return sparse;
}

BIYOS_ldlrep report_of(std::vector<BIYOS_index> &zeros)
{
    BIYOS_ldlrep rep{};
    rep.size = sizeof rep;
    rep.zeroidx = zeros.data();
    return rep;
}

class BuiltinTest : public testing::TestWithParam<const char *>
{
  protected:
    void SetUp() override
    {
        table.size = sizeof table;
        ASSERT_EQ(BIYOS_getenvldl(env.get(), GetParam(), &table, &data), BIYOS_OK);
        ASSERT_EQ(table.newinst(data, &inst), BIYOS_OK);
    }

    void TearDown() override { table.freeinst(inst); }

    int analyse(const Sparse &a, const BIYOS_int *sign = nullptr)
    {
        return table
            .analyse(a.n, a.cnt.data(), a.row.data(), sign, nullptr, nullptr, nullptr, inst);
    }

    int factor(const Sparse &a, BIYOS_ldlrep &rep)
    {
        return table.factor(a.val.data(), &rep, inst);
    }

    Block solved(const Block &b)
    {
        Block x = b;
        EXPECT_EQ(table.solve(b.columns(), x.values().data(), inst), BIYOS_OK);
        return x;
    }

    std::string message() const { return env.message(); }

    Env env;
    BIYOS_ldl table{};
    void *data = nullptr;
    void *inst = nullptr;
    biyos::Env core;
    Tolerances tolerances{Lookup(core.options())};
};

int user_analyse(BIYOS_index,
                 const BIYOS_offset *,
                 const BIYOS_index *,
                 const BIYOS_int *,
                 const BIYOS_index *,
                 const BIYOS_index *,
                 const BIYOS_real *,
                 void *)
{
    return 0;
}

int user_factor(const BIYOS_real *, BIYOS_ldlrep *, void *)
{
    return 0;
}

int user_solve(BIYOS_index, BIYOS_real *, void *)
{
    return 0;
}

int user_flags(BIYOS_mask *flg, void *)
{
    *flg = BIYOS_LDLFLG_DET;
    return 0;
}

BIYOS_ldl user_table()
{
    BIYOS_ldl table{};
    table.size = sizeof table;
    table.analyse = user_analyse;
    table.factor = user_factor;
    table.solve = user_solve;
    table.getflg = user_flags;
    return table;
}

struct Inside
{
    BIYOS_env *env;
    BIYOS_status status;
    void *data;
};

void read_inside(const BIYOS_event *, void *data)
{
    Inside &inside = *static_cast<Inside *>(data);
    BIYOS_ldl table{};
    table.size = sizeof table;
    inside.status = BIYOS_getenvldl(inside.env, "lapack", &table, &inside.data);
}

BIYOS_ldl filled_table(std::size_t size)
{
    BIYOS_ldl table{};
    std::memset(&table, 0xab, sizeof table);
    table.size = size;
    return table;
}

}

TEST_P(BuiltinTest, Indefinite)
{
    for (std::uint64_t seed = 1; seed <= kSeeds; ++seed)
    {
        const System system = indefinite(seed, kSizes);
        const Sparse a = sparse_of(system.matrix);
        std::vector<BIYOS_index> zeros(to_size(a.n), -1);
        BIYOS_ldlrep rep = report_of(zeros);
        ASSERT_EQ(analyse(a), BIYOS_OK);
        ASSERT_EQ(factor(a, rep), BIYOS_OK);
        EXPECT_EQ(rep.clm, BIYOS_LDLCLM_EXACT);
        EXPECT_EQ(rep.npos, system.inertia.positive);
        EXPECT_EQ(rep.nneg, system.inertia.negative);
        EXPECT_EQ(rep.nzero, 0);
        EXPECT_EQ(rep.rank, a.n);
        EXPECT_EQ(rep.npert, 0);
        EXPECT_EQ(rep.size, sizeof rep);
        EXPECT_EQ(rep.zeroidx, zeros.data());
        const Block b = sides(a.n, kSides);
        expect_close(tolerances, applied(system.matrix, solved(b)), b);
    }
}

TEST_P(BuiltinTest, Singular)
{
    const System system = dependent();
    const Sparse a = sparse_of(system.matrix);
    std::vector<BIYOS_index> zeros(to_size(a.n), -1);
    BIYOS_ldlrep rep = report_of(zeros);
    ASSERT_EQ(analyse(a), BIYOS_OK);
    ASSERT_EQ(factor(a, rep), BIYOS_OK);
    EXPECT_EQ(rep.npos, system.inertia.positive);
    EXPECT_EQ(rep.nneg, system.inertia.negative);
    EXPECT_EQ(rep.nzero, 1);
    EXPECT_EQ(rep.rank, 4);
    EXPECT_GE(zeros[0], 0);
    EXPECT_LT(zeros[0], a.n);
    EXPECT_EQ(zeros[1], -1);
    std::vector<Real> rhs(to_size(a.n), 1.0);
    EXPECT_EQ(table.solve(1, rhs.data(), inst), BIYOS_ERR_BADARG);
    EXPECT_EQ(message(), "invalid argument: solve: factor has 1 zero pivots");
    BIYOS_ldlrep unlisted = report_of(zeros);
    unlisted.zeroidx = nullptr;
    ASSERT_EQ(factor(a, unlisted), BIYOS_OK);
    EXPECT_EQ(unlisted.nzero, 1);
}

TEST_P(BuiltinTest, Zeros)
{
    const Sparse a{.n = 4, .cnt = {1, 1, 1, 1}, .row = {0, 1, 2, 3}, .val = {1.0, 0.0, -2.0, 0.0}};
    const std::vector<BIYOS_index> order{3, 2, 1, 0};
    std::vector<BIYOS_index> zeros(to_size(a.n), -1);
    BIYOS_ldlrep rep = report_of(zeros);
    ASSERT_EQ(table.analyse(a.n,
                            a.cnt.data(),
                            a.row.data(),
                            nullptr,
                            nullptr,
                            order.data(),
                            nullptr,
                            inst),
              BIYOS_OK);
    ASSERT_EQ(factor(a, rep), BIYOS_OK);
    EXPECT_EQ(rep.nzero, 2);
    EXPECT_EQ(rep.rank, 2);
    EXPECT_EQ(zeros, (std::vector<BIYOS_index>{1, 3, -1, -1}));
}

TEST_P(BuiltinTest, Kept)
{
    const System system = indefinite(1, kSizes);
    const Sparse a = sparse_of(system.matrix);
    std::vector<BIYOS_index> zeros(to_size(a.n));
    BIYOS_ldlrep rep = report_of(zeros);
    ASSERT_EQ(analyse(a), BIYOS_OK);
    ASSERT_EQ(factor(a, rep), BIYOS_OK);
    std::vector<BIYOS_int> signs(to_size(a.n), 1);
    signs[0] = 0;
    EXPECT_EQ(analyse(a, signs.data()), BIYOS_ERR_BADARG);
    EXPECT_EQ(message(), "invalid argument: sign of 0: is 0, not 1 or -1");
    const Block b = sides(a.n, 1);
    expect_close(tolerances, applied(system.matrix, solved(b)), b);
    ASSERT_EQ(factor(a, rep), BIYOS_OK);
    EXPECT_EQ(rep.nneg, system.inertia.negative);
    expect_close(tolerances, applied(system.matrix, solved(b)), b);
}

TEST_P(BuiltinTest, Order)
{
    const Sparse a = sparse_of(dependent().matrix);
    std::vector<BIYOS_index> zeros(to_size(a.n));
    BIYOS_ldlrep rep = report_of(zeros);
    std::vector<Real> rhs(to_size(a.n), 1.0);
    EXPECT_EQ(factor(a, rep), BIYOS_ERR_BADARG);
    EXPECT_EQ(message(), "invalid argument: factor: has no analysis");
    EXPECT_EQ(table.solve(1, rhs.data(), inst), BIYOS_ERR_BADARG);
    EXPECT_EQ(message(), "invalid argument: solve: has no factor");
    ASSERT_EQ(analyse(a), BIYOS_OK);
    EXPECT_EQ(table.solve(1, rhs.data(), inst), BIYOS_ERR_BADARG);
    EXPECT_EQ(message(), "invalid argument: solve: has no factor");
}

TEST_P(BuiltinTest, Pattern)
{
    Sparse a = sparse_of(dependent().matrix);
    std::swap(a.row[1], a.row[2]);
    EXPECT_EQ(analyse(a), BIYOS_ERR_BADARG);
    EXPECT_EQ(message(), "invalid argument: column 0: unsorted rows");
    a = sparse_of(dependent().matrix);
    a.cnt[0] = -1;
    EXPECT_EQ(analyse(a), BIYOS_ERR_BADARG);
    EXPECT_EQ(message(), "invalid argument: argument 'cnt': -1 is negative at entry 0");
    EXPECT_EQ(table.analyse(-1, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, inst),
              BIYOS_ERR_BADARG);
    EXPECT_EQ(message(), "invalid argument: argument 'n': -1 is negative");
    EXPECT_EQ(table.analyse(2, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, inst),
              BIYOS_ERR_BADARG);
    EXPECT_EQ(message(), "invalid argument: argument 'cnt': is null");
}

TEST_P(BuiltinTest, Hints)
{
    const Sparse a = sparse_of(dependent().matrix);
    const std::vector<BIYOS_int> wide{1, 1, 1, 300, -1};
    EXPECT_EQ(analyse(a, wide.data()), BIYOS_ERR_BADARG);
    EXPECT_EQ(message(), "invalid argument: argument 'sign': 300 is out of range at entry 3");
    const std::vector<BIYOS_int> zero{1, 1, 1, 0, -1};
    EXPECT_EQ(analyse(a, zero.data()), BIYOS_ERR_BADARG);
    EXPECT_EQ(message(), "invalid argument: sign of 3: is 0, not 1 or -1");
    const std::vector<BIYOS_int> signs{1, 1, 1, -1, -1};
    EXPECT_EQ(analyse(a, signs.data()), BIYOS_OK);
}

TEST_P(BuiltinTest, Advice)
{
    const System system = dependent();
    const Sparse a = sparse_of(system.matrix);
    const std::vector<BIYOS_index> pairs{3, -1, -1, 0, -1};
    const std::vector<BIYOS_index> order{4, 3, 2, 1, 0};
    const std::vector<BIYOS_real> scale{0.5, 1.0, 1.0, 2.0, 2.0};
    const auto hinted = [&](const BIYOS_index *pair, const BIYOS_index *perm, const BIYOS_real *d)
    { return table.analyse(a.n, a.cnt.data(), a.row.data(), nullptr, pair, perm, d, inst); };
    ASSERT_EQ(hinted(pairs.data(), order.data(), scale.data()), BIYOS_OK);
    std::vector<BIYOS_index> zeros(to_size(a.n));
    BIYOS_ldlrep rep = report_of(zeros);
    ASSERT_EQ(factor(a, rep), BIYOS_OK);
    EXPECT_EQ(rep.npos, system.inertia.positive);
    EXPECT_EQ(rep.nneg, system.inertia.negative);
    EXPECT_EQ(rep.nzero, system.inertia.zero);
    const std::vector<BIYOS_index> repeated{4, 3, 2, 1, 1};
    EXPECT_EQ(hinted(nullptr, repeated.data(), nullptr), BIYOS_ERR_BADARG);
    EXPECT_EQ(message(), "invalid argument: position 4: repeated index 1");
    const std::vector<BIYOS_real> flat{0.5, 1.0, 0.0, 2.0, 2.0};
    EXPECT_EQ(hinted(nullptr, nullptr, flat.data()), BIYOS_ERR_BADARG);
    EXPECT_EQ(message(), "invalid argument: scale of 2: 0 is not positive and finite");
    const std::vector<BIYOS_index> far{5, -1, -1, -1, -1};
    EXPECT_EQ(hinted(far.data(), nullptr, nullptr), BIYOS_ERR_BADARG);
    EXPECT_EQ(message(), "invalid argument: pair of 0: partner 5 out of range");
}

TEST_P(BuiltinTest, Sizes)
{
    const Sparse a = sparse_of(dependent().matrix);
    std::vector<BIYOS_index> zeros(to_size(a.n));
    BIYOS_ldlrep rep = report_of(zeros);
    ASSERT_EQ(analyse(a), BIYOS_OK);
    EXPECT_EQ(table.factor(nullptr, &rep, inst), BIYOS_ERR_BADARG);
    EXPECT_EQ(message(), "invalid argument: argument 'val': is null");
    EXPECT_EQ(table.factor(a.val.data(), nullptr, inst), BIYOS_ERR_BADARG);
    EXPECT_EQ(message(), "invalid argument: argument 'rep': is null");
    rep.size = offsetof(BIYOS_ldlrep, ndelay);
    EXPECT_EQ(factor(a, rep), BIYOS_ERR_BADARG);
    const std::string below = std::to_string(offsetof(BIYOS_ldlrep, ndelay) + sizeof(BIYOS_index));
    EXPECT_EQ(message(),
              "invalid argument: argument 'rep': has size " +
                  std::to_string(offsetof(BIYOS_ldlrep, ndelay)) + ", below " + below);
    rep.size = sizeof rep;
    ASSERT_EQ(factor(a, rep), BIYOS_OK);
    EXPECT_EQ(table.solve(-1, nullptr, inst), BIYOS_ERR_BADARG);
    EXPECT_EQ(message(), "invalid argument: argument 'nrhs': -1 is negative");
    EXPECT_EQ(table.solve(1, nullptr, inst), BIYOS_ERR_BADARG);
    EXPECT_EQ(message(), "invalid argument: argument 'rhs': is null");
}

TEST_P(BuiltinTest, Instance)
{
    BIYOS_mask flags = 0;
    EXPECT_EQ(table.newinst(data, nullptr), BIYOS_ERR_BADARG);
    const std::string held = "invalid argument: argument 'inst': is null";
    EXPECT_EQ(message(), held);
    EXPECT_EQ(table.analyse(0, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr),
              BIYOS_ERR_BADARG);
    EXPECT_EQ(table.factor(nullptr, nullptr, nullptr), BIYOS_ERR_BADARG);
    EXPECT_EQ(table.solve(0, nullptr, nullptr), BIYOS_ERR_BADARG);
    EXPECT_EQ(table.improve(nullptr, nullptr), BIYOS_ERR_BADARG);
    EXPECT_EQ(table.getflg(&flags, nullptr), BIYOS_ERR_BADARG);
    EXPECT_EQ(table.newinst(nullptr, nullptr), BIYOS_ERR_BADARG);
    EXPECT_EQ(message(), held);
    EXPECT_EQ(table.getflg(nullptr, data), BIYOS_ERR_BADARG);
    EXPECT_EQ(message(), "invalid argument: argument 'flg': is null");
    EXPECT_EQ(table.improve(nullptr, inst), BIYOS_ERR_BADARG);
    EXPECT_EQ(message(), "invalid argument: argument 'done': is null");
    EXPECT_EQ(BIYOS_freeenv(env.get()), BIYOS_ERR_BADARG);
    EXPECT_EQ(message(),
              "invalid argument: environment: has a model, a result or a linear solver instance "
              "that is not freed");
    BIYOS_ldl again{};
    again.size = sizeof again;
    void *same = nullptr;
    ASSERT_EQ(BIYOS_getenvldl(env.get(), GetParam(), &again, &same), BIYOS_OK);
    EXPECT_EQ(same, data);
    EXPECT_EQ(std::memcmp(&again, &table, sizeof again), 0);
}

TEST_P(BuiltinTest, Improve)
{
    BIYOS_int done = -1;
    ASSERT_EQ(table.improve(&done, inst), BIYOS_OK);
    EXPECT_EQ(done, std::string(GetParam()) == "multifrontal" ? 1 : 0);
}

INSTANTIATE_TEST_SUITE_P(Reader, BuiltinTest, testing::Values("multifrontal", "lapack"));

TEST(ReaderTest, Flags)
{
    const Env env;
    BIYOS_ldl table{};
    table.size = sizeof table;
    void *data = nullptr;
    BIYOS_mask flags = 0;
    ASSERT_EQ(BIYOS_getenvldl(env.get(), "lapack", &table, &data), BIYOS_OK);
    ASSERT_EQ(table.getflg(&flags, data), BIYOS_OK);
    EXPECT_EQ(flags, kSerial);
    ASSERT_EQ(BIYOS_getenvldl(env.get(), "multifrontal", &table, &data), BIYOS_OK);
    ASSERT_EQ(table.getflg(&flags, data), BIYOS_OK);
    EXPECT_EQ(flags, kSerial | BIYOS_LDLFLG_INVAR);
    ASSERT_EQ(BIYOS_setenvstropt(env.get(), BIYOS_OPT_LAKERNEL, "blas"), BIYOS_OK);
    ASSERT_EQ(table.getflg(&flags, data), BIYOS_OK);
    EXPECT_EQ(flags, kSerial);
}

TEST(ReaderTest, User)
{
    const Env env;
    const BIYOS_ldl user = user_table();
    int marker = 0;
    ASSERT_EQ(BIYOS_addenvldl(env.get(), "mine", &user, &marker), BIYOS_OK);
    BIYOS_ldl table{};
    table.size = sizeof table;
    void *data = nullptr;
    ASSERT_EQ(BIYOS_getenvldl(env.get(), "mine", &table, &data), BIYOS_OK);
    EXPECT_EQ(data, &marker);
    EXPECT_EQ(std::memcmp(&table, &user, sizeof table), 0);
    ASSERT_EQ(BIYOS_delenvldl(env.get(), "mine"), BIYOS_OK);
    EXPECT_EQ(BIYOS_getenvldl(env.get(), "mine", &table, &data), BIYOS_ERR_BADARG);
    EXPECT_EQ(env.message(), "invalid argument: factor brick 'mine': is not registered");
}

TEST(ReaderTest, Hook)
{
    const Env env;
    Inside inside{.env = env.get(), .status = BIYOS_ERR_INTERNAL, .data = nullptr};
    BIYOS_index id = 0;
    ASSERT_EQ(
        BIYOS_addenvhook(env.get(), read_inside, &inside, BIYOS_EVTKND_MSG, BIYOS_EVTLVL_ERR, &id),
        BIYOS_OK);
    BIYOS_ldl table{};
    table.size = sizeof table;
    void *data = nullptr;
    EXPECT_EQ(BIYOS_getenvldl(env.get(), "amd", &table, &data), BIYOS_ERR_BADARG);
    EXPECT_EQ(inside.status, BIYOS_OK);
    ASSERT_EQ(BIYOS_getenvldl(env.get(), "lapack", &table, &data), BIYOS_OK);
    EXPECT_EQ(inside.data, data);
    EXPECT_EQ(BIYOS_delenvhook(env.get(), id), BIYOS_OK);
}

TEST(ReaderTest, OlderUser)
{
    const Env env;
    BIYOS_ldl user = user_table();
    user.size = offsetof(BIYOS_ldl, newinst);
    ASSERT_EQ(BIYOS_addenvldl(env.get(), "old", &user, nullptr), BIYOS_OK);
    BIYOS_ldl table = filled_table(sizeof(BIYOS_ldl));
    void *data = &table;
    ASSERT_EQ(BIYOS_getenvldl(env.get(), "old", &table, &data), BIYOS_OK);
    EXPECT_EQ(data, nullptr);
    EXPECT_EQ(table.solve, user_solve);
    EXPECT_EQ(table.newinst, nullptr);
    EXPECT_EQ(table.getflg, nullptr);
}

TEST(ReaderTest, Short)
{
    const Env env;
    void *data = nullptr;
    BIYOS_ldl table = filled_table(offsetof(BIYOS_ldl, getflg));
    const BIYOS_ldl untouched = table;
    ASSERT_EQ(BIYOS_getenvldl(env.get(), "lapack", &table, &data), BIYOS_OK);
    EXPECT_EQ(table.size, offsetof(BIYOS_ldl, getflg));
    EXPECT_NE(table.freeinst, untouched.freeinst);
    EXPECT_EQ(std::memcmp(&table.getflg, &untouched.getflg, 2 * sizeof(void *)), 0);
    table.size = offsetof(BIYOS_ldl, freeinst);
    EXPECT_EQ(BIYOS_getenvldl(env.get(), "lapack", &table, &data), BIYOS_ERR_BADARG);
    const std::string reason = std::to_string(offsetof(BIYOS_ldl, freeinst)) + ", below " +
                               std::to_string(offsetof(BIYOS_ldl, getflg));
    EXPECT_EQ(env.message(), "invalid argument: argument 'table': has size " + reason);
    table.size = offsetof(BIYOS_ldl, getflg) + 1;
    EXPECT_EQ(BIYOS_getenvldl(env.get(), "lapack", &table, &data), BIYOS_ERR_BADARG);
    EXPECT_EQ(env.message(),
              "invalid argument: argument 'table': has size " + std::to_string(table.size) +
                  ", ending inside a member");
}

TEST(ReaderTest, Newer)
{
    struct Grown
    {
        BIYOS_ldl table;
        int (*later)(void *);
    };
    const Env env;
    Grown grown{.table = filled_table(sizeof(Grown)), .later = nullptr};
    void *data = nullptr;
    ASSERT_EQ(BIYOS_getenvldl(env.get(), "multifrontal", &grown.table, &data), BIYOS_OK);
    EXPECT_EQ(grown.table.size, sizeof(Grown));
    EXPECT_NE(grown.table.improve, nullptr);
    EXPECT_EQ(grown.later, nullptr);
}

TEST(ReaderTest, Refused)
{
    const Env env;
    BIYOS_ldl table{};
    table.size = sizeof table;
    void *data = nullptr;
    EXPECT_EQ(BIYOS_getenvldl(nullptr, "lapack", &table, &data), BIYOS_ERR_BADARG);
    EXPECT_EQ(BIYOS_getenvldl(env.get(), nullptr, &table, &data), BIYOS_ERR_BADARG);
    EXPECT_EQ(env.message(), "invalid argument: argument 'name': is null");
    EXPECT_EQ(BIYOS_getenvldl(env.get(), "lapack", nullptr, &data), BIYOS_ERR_BADARG);
    EXPECT_EQ(env.message(), "invalid argument: argument 'table': is null");
    EXPECT_EQ(BIYOS_getenvldl(env.get(), "lapack", &table, nullptr), BIYOS_ERR_BADARG);
    EXPECT_EQ(env.message(), "invalid argument: argument 'data': is null");
    EXPECT_EQ(BIYOS_getenvldl(env.get(), "amd", &table, &data), BIYOS_ERR_BADARG);
    EXPECT_EQ(env.message(), "invalid argument: factor brick 'amd': is not registered");
}
