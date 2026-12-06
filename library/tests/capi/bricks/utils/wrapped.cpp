#include "wrapped.hpp"

#include "entered.hpp"
#include "environment.hpp"

#include "biyos/biyos.h"
#include "capi/bricks/bricks.hpp"
#include "capi/bricks/solver.hpp"
#include "core/env/env.hpp"
#include "core/numbers.hpp"
#include "core/options/lookup.hpp"
#include "core/timing/timer.hpp"
#include "linalg/factor/factor.hpp"
#include "linalg/sparse/block.hpp"
#include "linalg/sparse/pattern.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <utility>
#include <vector>

namespace biyos::test
{

namespace
{

using Claim = linalg::Report::Claim;

struct Wrapped
{
    std::unique_ptr<Env> env = linalg_env();
    TimingTree tree;
    std::unique_ptr<linalg::LinearSolver> lapack =
        env->registry().make<linalg::LinearSolver>("lapack", Lookup(env->options()));
    linalg::LinearSolver &solver = *lapack;
    Index size = 0;
    Offset entries = 0;

    Timing timing() { return {env->stream(), tree}; }
};

Wrapped &wrapped(void *inst)
{
    return *static_cast<Wrapped *>(inst);
}

template <typename Body> int caught(Body body) noexcept
{
    try
    {
        body();
        return 0;
    }
    catch (...)
    {
        return -1;
    }
}

template <typename T> std::span<const T> listed(const T *items, BIYOS_index n)
{
    return items == nullptr ? std::span<const T>() : std::span<const T>(items, to_size(n));
}

linalg::Pattern pattern_of(BIYOS_index n, const BIYOS_offset *cnt, const BIYOS_index *row)
{
    std::vector<Offset> starts(to_size(n) + 1, 0);
    for (std::size_t j = 0; j < to_size(n); ++j)
    {
        starts[j + 1] = starts[j] + cnt[j];
    }
    const std::span<const BIYOS_index> rows(row, to_size(starts.back()));
    return linalg::Pattern(n, std::move(starts), std::vector<Index>(rows.begin(), rows.end()));
}

std::vector<std::int8_t> signs_of(std::span<const BIYOS_int> sign)
{
    std::vector<std::int8_t> signs;
    for (const BIYOS_int value : sign)
    {
        signs.push_back(static_cast<std::int8_t>(value));
    }
    return signs;
}

BIYOS_int claim_of(Claim claim)
{
    switch (claim)
    {
    case Claim::Exact:
        return BIYOS_LDLCLM_EXACT;
    case Claim::Perturbed:
        return BIYOS_LDLCLM_PERTURBED;
    case Claim::None:
        return BIYOS_LDLCLM_NONE;
    }
    return BIYOS_LDLCLM_NONE;
}

void analysed(Wrapped &w, const linalg::Pattern &pattern, const linalg::Hints &hints)
{
    w.solver.analyse(pattern, hints, w.timing());
    w.size = pattern.size();
    w.entries = pattern.entries();
}

void factored(Wrapped &w, const BIYOS_real *val, BIYOS_ldlrep &rep)
{
    const linalg::Report &report = w.solver.factor({val, to_size(w.entries)}, w.timing());
    rep.clm = claim_of(report.claim);
    rep.npos = report.inertia.positive;
    rep.nneg = report.inertia.negative;
    rep.nzero = report.inertia.zero;
    rep.rank = report.rank;
    rep.perturbed = report.perturbed;
    rep.delayed = report.delayed;
    std::ranges::copy(report.zeros, rep.zeroidx);
}

void solved(Wrapped &w, BIYOS_index nrhs, BIYOS_real *rhs)
{
    linalg::Block block(w.size, nrhs);
    const std::span<BIYOS_real> side(rhs, block.values().size());
    std::ranges::copy(side, block.values().begin());
    w.solver.solve(linalg::Part::All, block, w.timing());
    std::ranges::copy(block.values(), side.begin());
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
    const std::vector<std::int8_t> signs = signs_of(listed(sign, n));
    const linalg::Hints hints{.signs = signs,
                              .pairs = listed(pair, n),
                              .order = listed(order, n),
                              .scale = listed(scale, n)};
    return caught([&] { analysed(wrapped(inst), pattern_of(n, cnt, row), hints); });
}

int factor(const BIYOS_real *val, BIYOS_ldlrep *rep, void *inst)
{
    return caught([&] { factored(wrapped(inst), val, *rep); });
}

int solve(BIYOS_index nrhs, BIYOS_real *rhs, void *inst)
{
    return caught([&] { solved(wrapped(inst), nrhs, rhs); });
}

int newinst(void *, void **inst)
{
    return caught([&] { *inst = std::make_unique<Wrapped>().release(); });
}

void freeinst(void *inst)
{
    std::unique_ptr<Wrapped>(static_cast<Wrapped *>(inst)).reset();
}

int getflg(BIYOS_mask *flg, void *)
{
    *flg = BIYOS_LDLFLG_INERTIA | BIYOS_LDLFLG_REENTRANT | BIYOS_LDLFLG_REPEATABLE;
    return 0;
}

int improve(BIYOS_int *done, void *inst)
{
    *done = wrapped(inst).solver.improve() ? 1 : 0;
    return 0;
}

}

BIYOS_ldl wrapped_table()
{
    return {.size = sizeof(BIYOS_ldl),
            .analyse = analyse,
            .factor = factor,
            .solve = solve,
            .newinst = newinst,
            .freeinst = freeinst,
            .getflg = getflg,
            .improve = improve};
}

std::unique_ptr<biyos::Env> factor_env()
{
    auto env = linalg_env();
    const BIYOS_ldl table = wrapped_table();
    const BIYOS_status status =
        entered<capi::add_brick<capi::UserSolver>>(*env,
                                                   "table",
                                                   &table,
                                                   static_cast<void *>(nullptr));
    EXPECT_EQ(status, BIYOS_OK);
    return env;
}

}
