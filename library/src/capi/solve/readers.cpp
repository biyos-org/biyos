#include "biyos/biyos.h"

#include "capi/model/selection.hpp"
#include "capi/solve/result.hpp"
#include "capi/utils/arrays.hpp"
#include "capi/utils/entry.hpp"
#include "core/numbers.hpp"
#include "model/model.hpp"
#include "model/utils/checks.hpp"
#include "solver/result.hpp"

#include <algorithm>
#include <cstddef>
#include <span>
#include <vector>

using biyos::check_span;
using biyos::Family;
using biyos::Index;
using biyos::noun_of;
using biyos::Real;
using biyos::to_index;
using biyos::to_size;
using biyos::capi::check_known;
using biyos::capi::guarded;
using biyos::capi::List;
using biyos::capi::Range;
using biyos::capi::require;
using biyos::capi::selected;
using biyos::capi::span_of;
using biyos::solver::Point;
using biyos::solver::Result;

namespace
{

struct Values
{
    Family family;
    std::vector<Real> Point::*array;
};

constexpr Values kPrimal{.family = Family::Variable, .array = &Point::x};
constexpr Values kRows{.family = Family::Constraint, .array = &Point::rows};
constexpr Values kBounds{.family = Family::Variable, .array = &Point::bounds};

void get_objective(const Result &result, BIYOS_real *val)
{
    *require(val, "val") = result.objective;
}

void get_bound(const Result &result, BIYOS_real *val)
{
    *require(val, "val") = result.bound;
}

void get_listed(const Result &result, Values values, List list, BIYOS_real *val)
{
    const std::vector<Real> &from = result.point.*values.array;
    const Index total = to_index(from.size());
    const std::span<const Index> chosen = selected(values.family, total, list);
    check_known(values.family, total, chosen);
    const std::span<BIYOS_real> to = span_of(val, chosen.size(), "val");
    std::ranges::transform(chosen, to.begin(), [&](Index i) { return from[to_size(i)]; });
}

void get_ranged(const Result &result, Values values, Range range, BIYOS_real *val)
{
    const std::span<const Real> from = result.point.*values.array;
    check_span(noun_of(values.family), range.start, range.stop, to_index(from.size()));
    const std::size_t count = to_size(range.stop - range.start);
    const std::span<const Real> part = from.subspan(to_size(range.start), count);
    const std::span<BIYOS_real> to = span_of(val, part.size(), "val");
    std::ranges::copy(part, to.begin());
}

}

BIYOS_int BIYOS_getrestrm(const BIYOS_result *res)
{
    return res == nullptr ? BIYOS_TRM_NONE : static_cast<BIYOS_int>(res->core.termination);
}

BIYOS_int BIYOS_getresprim(const BIYOS_result *res)
{
    return res == nullptr ? BIYOS_RES_NONE : static_cast<BIYOS_int>(res->core.primal);
}

BIYOS_int BIYOS_getresdual(const BIYOS_result *res)
{
    return res == nullptr ? BIYOS_RES_NONE : static_cast<BIYOS_int>(res->core.dual);
}

BIYOS_int BIYOS_getresclm(const BIYOS_result *res)
{
    return res == nullptr ? BIYOS_CLM_NONE : static_cast<BIYOS_int>(res->core.claim);
}

BIYOS_int BIYOS_getresfit(const BIYOS_result *res)
{
    return res == nullptr ? BIYOS_FIT_NONE : static_cast<BIYOS_int>(res->core.fit);
}

BIYOS_status BIYOS_getresobj(const BIYOS_result *res, BIYOS_real *val)
{
    return guarded<get_objective>(res, val);
}

BIYOS_status BIYOS_getresbnd(const BIYOS_result *res, BIYOS_real *val)
{
    return guarded<get_bound>(res, val);
}

BIYOS_offset BIYOS_getnresnode(const BIYOS_result *res)
{
    return res == nullptr ? 0 : res->core.nodes;
}

BIYOS_status BIYOS_getresxsp(const BIYOS_result *res,
                             BIYOS_index n,
                             const BIYOS_index *var,
                             BIYOS_real *val)
{
    return guarded<get_listed>(res, kPrimal, List{n, var}, val);
}

BIYOS_status BIYOS_getresxrg(const BIYOS_result *res,
                             BIYOS_index beg,
                             BIYOS_index end,
                             BIYOS_real *val)
{
    return guarded<get_ranged>(res, kPrimal, Range{beg, end}, val);
}

BIYOS_status BIYOS_getresconmulsp(const BIYOS_result *res,
                                  BIYOS_index n,
                                  const BIYOS_index *con,
                                  BIYOS_real *val)
{
    return guarded<get_listed>(res, kRows, List{n, con}, val);
}

BIYOS_status BIYOS_getresconmulrg(const BIYOS_result *res,
                                  BIYOS_index beg,
                                  BIYOS_index end,
                                  BIYOS_real *val)
{
    return guarded<get_ranged>(res, kRows, Range{beg, end}, val);
}

BIYOS_status BIYOS_getresvarmulsp(const BIYOS_result *res,
                                  BIYOS_index n,
                                  const BIYOS_index *var,
                                  BIYOS_real *val)
{
    return guarded<get_listed>(res, kBounds, List{n, var}, val);
}

BIYOS_status BIYOS_getresvarmulrg(const BIYOS_result *res,
                                  BIYOS_index beg,
                                  BIYOS_index end,
                                  BIYOS_real *val)
{
    return guarded<get_ranged>(res, kBounds, Range{beg, end}, val);
}
