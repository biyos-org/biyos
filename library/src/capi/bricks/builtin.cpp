#include "capi/bricks/builtin.hpp"

#include "biyos/biyos.h"
#include "capi/bricks/flags.hpp"
#include "capi/bricks/report.hpp"
#include "capi/utils/arrays.hpp"
#include "capi/utils/entry.hpp"
#include "core/env/env.hpp"
#include "core/env/error.hpp"
#include "core/numbers.hpp"
#include "core/options/lookup.hpp"
#include "core/text/text.hpp"
#include "core/timing/timer.hpp"
#include "linalg/factor/factor.hpp"
#include "linalg/sparse/block.hpp"
#include "linalg/sparse/pattern.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace biyos::capi
{

namespace
{

using linalg::LinearSolver;

struct Instance
{
    Instance(BIYOS_env *owner, std::unique_ptr<LinearSolver> made)
        : env(owner), handle(owner->core), solver(std::move(made))
    {
    }

    BIYOS_env *env;
    Env::Handle handle;
    std::unique_ptr<LinearSolver> solver;
    Index size = 0;
    Offset entries = 0;
    linalg::Block block{0, 0};
};

template <typename T> BIYOS_env *env_of(void *pointer) noexcept
{
    return pointer == nullptr ? nullptr : static_cast<T *>(pointer)->env;
}

Instance &instance_of(void *inst)
{
    return *static_cast<Instance *>(inst);
}

std::unique_ptr<LinearSolver> made(Env &env, const void *data)
{
    const Builtin &builtin = *static_cast<const Builtin *>(data);
    return env.registry().make<LinearSolver>(builtin.name, Lookup(env.options()));
}

std::vector<std::int8_t> signs_of(std::span<const BIYOS_int> signs)
{
    using Limits = std::numeric_limits<std::int8_t>;
    std::vector<std::int8_t> narrowed(signs.size());
    for (std::size_t k = 0; k < signs.size(); ++k)
    {
        if (signs[k] < Limits::lowest() || signs[k] > (Limits::max)())
        {
            const std::string reason =
                text_of(signs[k]) + " is out of range at entry " + text_of(k);
            throw Error(ErrorKind::InvalidArgument, "argument 'sign'", reason);
        }
        narrowed[k] = static_cast<std::int8_t>(signs[k]);
    }
    return narrowed;
}

void flagged(Env &env, void *data, BIYOS_mask *flg)
{
    require(flg, "flg");
    *flg = flags_of(made(env, data)->capabilities());
}

void instantiated(Env &env, void *data, void **inst)
{
    *require(inst, "inst") = nullptr;
    BIYOS_env *owner = static_cast<const Builtin *>(data)->env;
    *inst = std::make_unique<Instance>(owner, made(env, data)).release();
}

void analysed(Env &env,
              void *inst,
              BIYOS_index n,
              const BIYOS_offset *cnt,
              const BIYOS_index *row,
              const BIYOS_int *sign,
              const BIYOS_index *pair,
              const BIYOS_index *order,
              const BIYOS_real *scale)
{
    Instance &instance = instance_of(inst);
    const std::size_t size = length(n);
    std::vector<Offset> starts = starts_of(size, listed(n, cnt, "cnt").data());
    const std::span<const BIYOS_index> rows = span_of(row, to_size(starts.back()), "row");
    const linalg::Pattern pattern(n, std::move(starts), {rows.begin(), rows.end()});
    const std::vector<std::int8_t> signs = signs_of(given(sign, size));
    const linalg::Hints hints{.signs = signs,
                              .pairs = given(pair, size),
                              .order = given(order, size),
                              .scale = given(scale, size)};
    TimingTree tree;
    instance.solver->analyse(pattern, hints, {.stream = env.stream(), .tree = tree});
    instance.size = n;
    instance.entries = pattern.entries();
}

void factored(Env &env, void *inst, const BIYOS_real *val, BIYOS_ldlrep *rep)
{
    Instance &instance = instance_of(inst);
    check_size(*require(rep, "rep"));
    const std::span<const Real> values = span_of(val, to_size(instance.entries), "val");
    TimingTree tree;
    write_report(instance.solver->factor(values, {.stream = env.stream(), .tree = tree}), *rep);
}

linalg::Block &workspace(Instance &instance, BIYOS_index nrhs)
{
    if (instance.block.rows() != instance.size || instance.block.columns() != nrhs)
    {
        instance.block = linalg::Block(instance.size, nrhs);
    }
    return instance.block;
}

void solved(Env &env, void *inst, BIYOS_index nrhs, BIYOS_real *rhs)
{
    Instance &instance = instance_of(inst);
    const std::size_t count = length(nrhs, "nrhs");
    const std::span<Real> sides = span_of(rhs, to_size(instance.size) * count, "rhs");
    linalg::Block &block = workspace(instance, nrhs);
    std::ranges::copy(sides, block.values().begin());
    TimingTree tree;
    instance.solver->solve(linalg::Part::All, block, {.stream = env.stream(), .tree = tree});
    std::ranges::copy(block.values(), sides.begin());
}

void improved(Env &, void *inst, BIYOS_int *done)
{
    require(done, "done");
    *done = instance_of(inst).solver->improve() ? 1 : 0;
}

int builtin_flags(BIYOS_mask *flg, void *data)
{
    return guarded<flagged>(env_of<Builtin>(data), data, flg);
}

int builtin_new(void *data, void **inst)
{
    return guarded<instantiated>(env_of<Builtin>(data), data, inst);
}

void builtin_free(void *inst)
{
    delete static_cast<Instance *>(inst);
}

int builtin_analyse(BIYOS_index n,
                    const BIYOS_offset *cnt,
                    const BIYOS_index *row,
                    const BIYOS_int *sign,
                    const BIYOS_index *pair,
                    const BIYOS_index *order,
                    const BIYOS_real *scale,
                    void *inst)
{
    return guarded<analysed>(env_of<Instance>(inst), inst, n, cnt, row, sign, pair, order, scale);
}

int builtin_factor(const BIYOS_real *val, BIYOS_ldlrep *rep, void *inst)
{
    return guarded<factored>(env_of<Instance>(inst), inst, val, rep);
}

int builtin_solve(BIYOS_index nrhs, BIYOS_real *rhs, void *inst)
{
    return guarded<solved>(env_of<Instance>(inst), inst, nrhs, rhs);
}

int builtin_improve(BIYOS_int *done, void *inst)
{
    return guarded<improved>(env_of<Instance>(inst), inst, done);
}

}

BIYOS_ldl builtin_table() noexcept
{
    return {.size = sizeof(BIYOS_ldl),
            .analyse = builtin_analyse,
            .factor = builtin_factor,
            .solve = builtin_solve,
            .newinst = builtin_new,
            .freeinst = builtin_free,
            .getflg = builtin_flags,
            .improve = builtin_improve};
}

std::vector<Builtin> builtins_of(BIYOS_env *env)
{
    std::vector<Builtin> builtins;
    for (std::string &name : env->core.registry().names<LinearSolver>())
    {
        builtins.push_back(Builtin{.env = env, .name = std::move(name)});
    }
    return builtins;
}

}
