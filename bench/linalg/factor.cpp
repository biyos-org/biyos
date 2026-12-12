#include "linalg/factor.hpp"

#include "linalg/backward.hpp"
#include "linalg/matrix.hpp"
#include "tool.hpp"

#include <biyos/biyos.h>

#include <memory>
#include <vector>

namespace bench
{

namespace
{

struct InstanceFree
{
    void (*free)(void *inst);

    void operator()(void *inst) const
    {
        if (free != nullptr)
        {
            free(inst);
        }
    }
};

using InstancePtr = std::unique_ptr<void, InstanceFree>;

struct Brick
{
    BIYOS_ldl table;
    InstancePtr instance;
};

Brick brick_of(BIYOS_env *env)
{
    const char *name = nullptr;
    check(env, BIYOS_getenvstropt(env, BIYOS_OPT_LALDL, &name));
    BIYOS_ldl table{};
    table.size = sizeof table;
    void *data = nullptr;
    check(env, BIYOS_getenvldl(env, name, &table, &data));
    if (table.newinst == nullptr)
    {
        return {.table = table, .instance = InstancePtr(data, {nullptr})};
    }
    void *inst = nullptr;
    check(env, table.newinst(data, &inst));
    return {.table = table, .instance = InstancePtr(inst, {table.freeinst})};
}

BIYOS_ldlrep factor(BIYOS_env *env, const Brick &brick, const Matrix &matrix)
{
    BIYOS_ldlrep report{};
    report.size = sizeof report;
    check(env, brick.table.factor(matrix.values.data(), &report, brick.instance.get()));
    return report;
}

}

Factored factored(BIYOS_env *env, const Matrix &matrix)
{
    const Brick brick = brick_of(env);
    void *const inst = brick.instance.get();
    const std::vector<double> ones(matrix.counts.size(), 1.0);
    const std::vector<double> b = product(matrix, ones);
    std::vector<double> x = b;
    const BIYOS_index n = matrix.size;
    const std::vector<BIYOS_int> signs = saddle_signs(matrix);
    Stopwatch watch;
    const BIYOS_offset *counts = matrix.counts.data();
    const BIYOS_index *rows = matrix.rows.data();
    check(env, brick.table.analyse(n, counts, rows, signs.data(), nullptr, nullptr, nullptr, inst));
    watch.lap("analyse");
    factor(env, brick, matrix);
    watch.lap("factor");
    Factored done{.times = {}, .report = factor(env, brick, matrix), .backward = std::nullopt};
    watch.lap("refactor");
    if (done.report.nzero == 0)
    {
        check(env, brick.table.solve(1, x.data(), inst));
        watch.lap("solve");
        done.backward = backward_of(matrix, b, x);
    }
    done.times = watch.times();
    return done;
}

}
