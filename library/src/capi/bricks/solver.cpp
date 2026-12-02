#include "capi/bricks/solver.hpp"

#include "biyos/biyos.h"
#include "capi/bricks/bound.hpp"
#include "capi/bricks/report.hpp"
#include "capi/utils/arrays.hpp"
#include "capi/utils/entry.hpp"
#include "capi/utils/returns.hpp"
#include "core/env/error.hpp"
#include "core/numbers.hpp"
#include "core/timing/timer.hpp"
#include "linalg/dense/tile.hpp"
#include "linalg/factor/factor.hpp"
#include "linalg/sparse/pattern.hpp"

#include <span>
#include <string>

namespace biyos::capi
{

UserSolver::UserSolver(const Bound<BIYOS_factor> &bound)
    : table_(bound.table), label_(bound.label), instance_(bound.data)
{
    if (table_.getflg != nullptr)
    {
        check_return(table_.getflg(&flags_, bound.data), label_, "getflg");
    }
    if (table_.newinst == nullptr)
    {
        flags_ &= ~BIYOS_FACTORFLG_REENTRANT;
        return;
    }
    instance_ = nullptr;
    check_return(table_.newinst(bound.data, &instance_), label_, "newinst");
}

UserSolver::~UserSolver()
{
    if (table_.freeinst != nullptr)
    {
        table_.freeinst(instance_);
    }
}

void UserSolver::check(const BIYOS_factor &table)
{
    require(table.analyse, "analyse");
    require(table.factor, "factor");
    require(table.solve, "solve");
    if (table.freeinst != nullptr && table.newinst == nullptr)
    {
        throw Error(ErrorKind::InvalidArgument, "argument 'table'", "has freeinst but no newinst");
    }
}

linalg::LinearSolver::Capabilities UserSolver::capabilities() const noexcept
{
    return {.inertia = claims(BIYOS_FACTORFLG_INERTIA),
            .threads = false,
            .reentrant = claims(BIYOS_FACTORFLG_REENTRANT),
            .repeatable = claims(BIYOS_FACTORFLG_REPEATABLE),
            .invariant = claims(BIYOS_FACTORFLG_INVARIANT),
            .quasidefinite = claims(BIYOS_FACTORFLG_QUASIDEFINITE),
            .inexact = false,
            .parallel_solve = false,
            .sparse_side = false,
            .schur = false,
            .bordering = false,
            .rank_update = false,
            .partial_refactor = false,
            .null_basis = false,
            .mixed_precision = false,
            .gpu = false,
            .out_of_core = false,
            .low_rank = false,
            .partial = false};
}

void UserSolver::do_analyse(const linalg::Pattern &pattern,
                            const linalg::Hints &hints,
                            linalg::Report &,
                            Timing)
{
    const Index n = pattern.size();
    counts_.resize(to_size(n));
    write_counts(pattern.starts(), counts_.data());
    signs_.assign(hints.signs.begin(), hints.signs.end());
    zeros_.assign(to_size(n), 0);
    check_return(table_.analyse(n,
                                counts_.data(),
                                pattern.rows().data(),
                                pointer_of(std::span<const BIYOS_int>(signs_)),
                                pointer_of(hints.pairs),
                                pointer_of(hints.order),
                                pointer_of(hints.scale),
                                instance_),
                 label_,
                 "analyse");
    size_ = n;
}

void UserSolver::do_factor(std::span<const Real> values, linalg::Report &report, Timing)
{
    BIYOS_factorrep given{};
    given.size = sizeof(given);
    given.zeroidx = zeros_.data();
    given.clm = BIYOS_FACTORCLM_NONE;
    check_return(table_.factor(values.data(), &given, instance_), label_, "factor");
    read_report(given, size_, report);
}

void UserSolver::do_solve(linalg::Part part, linalg::Tile<Real> panel, Timing)
{
    if (part != linalg::Part::All)
    {
        throw Error(ErrorKind::Internal, "solve", "partial solve is not claimed");
    }
    check_return(table_.solve(panel.columns(), panel.data(), instance_), label_, "solve");
}

bool UserSolver::do_improve()
{
    if (table_.improve == nullptr)
    {
        return false;
    }
    BIYOS_int done = 0;
    check_return(table_.improve(&done, instance_), label_, "improve");
    return done != 0;
}

bool UserSolver::claims(BIYOS_mask flag) const noexcept
{
    return (flags_ & flag) != 0;
}

}
