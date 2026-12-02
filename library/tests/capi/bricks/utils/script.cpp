#include "script.hpp"

#include "entered.hpp"

#include "biyos/biyos.h"
#include "capi/bricks/bricks.hpp"
#include "capi/bricks/solver.hpp"
#include "core/env/env.hpp"
#include "core/numbers.hpp"
#include "core/options/lookup.hpp"
#include "linalg/factor/factor.hpp"

#include <algorithm>
#include <memory>
#include <span>
#include <string_view>

namespace biyos::test
{

namespace
{

Script &script_of(void *data)
{
    return *static_cast<Script *>(data);
}

int code_of(const Script &script, std::string_view function)
{
    return script.failing == function ? script.code : 0;
}

int analyse(BIYOS_index n,
            const BIYOS_offset *cnt,
            const BIYOS_index *,
            const BIYOS_int *sign,
            const BIYOS_index *,
            const BIYOS_index *,
            const BIYOS_real *,
            void *inst)
{
    Script &script = script_of(inst);
    script.counts.assign(cnt, cnt + n);
    script.hinted = sign != nullptr;
    script.signs = sign == nullptr ? std::vector<BIYOS_int>() : std::vector(sign, sign + n);
    return code_of(script, "analyse");
}

int factor(const BIYOS_real *, BIYOS_factorrep *rep, void *inst)
{
    Script &script = script_of(inst);
    const BIYOS_factorrep given = *rep;
    script.seen = given.size;
    *rep = script.report;
    rep->size = given.size;
    rep->zeroidx = given.zeroidx;
    std::ranges::copy(script.zeros, given.zeroidx);
    return code_of(script, "factor");
}

int solve(BIYOS_index nrhs, BIYOS_real *, void *inst)
{
    Script &script = script_of(inst);
    script.widths.push_back(nrhs);
    return code_of(script, "solve");
}

int newinst(void *data, void **inst)
{
    Script &script = script_of(data);
    ++script.made;
    *inst = data;
    return code_of(script, "newinst");
}

void freeinst(void *inst)
{
    ++script_of(inst).freed;
}

int getflg(BIYOS_mask *flg, void *data)
{
    *flg = script_of(data).flags;
    return code_of(script_of(data), "getflg");
}

int improve(BIYOS_int *done, void *inst)
{
    *done = 1;
    return code_of(script_of(inst), "improve");
}

}

BIYOS_factor scripted_table()
{
    return {.size = sizeof(BIYOS_factor),
            .analyse = analyse,
            .factor = factor,
            .solve = solve,
            .newinst = newinst,
            .freeinst = freeinst,
            .getflg = getflg,
            .improve = improve};
}

BIYOS_factor older_table()
{
    BIYOS_factor table = scripted_table();
    table.size = capi::UserSolver::kFirst;
    return table;
}

BIYOS_status added(biyos::Env &env, const BIYOS_factor *table, Script &script)
{
    return entered<capi::add_brick<capi::UserSolver>>(env,
                                                      kUser,
                                                      table,
                                                      static_cast<void *>(&script));
}

std::unique_ptr<linalg::LinearSolver> made(const biyos::Env &env)
{
    return env.registry().make<linalg::LinearSolver>(kUser, Lookup(env.options()));
}

}
