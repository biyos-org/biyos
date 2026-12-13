#include "biyos/biyos.h"

#include "capi/model/selection.hpp"
#include "capi/utils/arrays.hpp"
#include "capi/utils/entry.hpp"
#include "core/numbers.hpp"
#include "model/model.hpp"
#include "model/utils/gather.hpp"

#include <span>
#include <vector>

using biyos::Family;
using biyos::Index;
using biyos::Model;
using biyos::Real;
using biyos::Session;
using biyos::capi::given;
using biyos::capi::guarded;
using biyos::capi::List;
using biyos::capi::Range;
using biyos::capi::selected;
using biyos::capi::writable;
using biyos::capi::write_array;

namespace
{

template <typename Selection>
void set_starts(Session &session, Family family, Selection selection, const BIYOS_real *start)
{
    Model &model = writable(session);
    const auto changed = selected(family, model.n_of(family), selection);
    model.set_starts(family, changed, given(start, changed.size()));
}

template <typename Selection>
void get_starts(const Session &session, Family family, Selection selection, BIYOS_real *start)
{
    const Model &model = session.model();
    const auto chosen = selected(family, model.n_of(family), selection);
    const std::vector<Real> starts =
        biyos::picked(chosen, [&](Index index) { return model.start_of(family, index); });
    write_array<BIYOS_real>(starts, start);
}

template <typename Selection>
void delete_starts(Session &session, Family family, Selection selection)
{
    Model &model = writable(session);
    model.delete_starts(family, selected(family, model.n_of(family), selection));
}

template <typename Selection>
void set_multiplier_starts(Session &session,
                           Family family,
                           Selection selection,
                           const BIYOS_real *mulstart)
{
    Model &model = writable(session);
    const auto changed = selected(family, model.n_of(family), selection);
    model.set_multiplier_starts(family, changed, given(mulstart, changed.size()));
}

template <typename Selection>
void get_multiplier_starts(const Session &session,
                           Family family,
                           Selection selection,
                           BIYOS_real *mulstart)
{
    const Model &model = session.model();
    const auto chosen = selected(family, model.n_of(family), selection);
    const auto start_of = [&](Index index) { return model.multiplier_start_of(family, index); };
    const std::vector<Real> starts = biyos::picked(chosen, start_of);
    write_array<BIYOS_real>(starts, mulstart);
}

template <typename Selection>
void delete_multiplier_starts(Session &session, Family family, Selection selection)
{
    Model &model = writable(session);
    model.delete_multiplier_starts(family, selected(family, model.n_of(family), selection));
}

}

BIYOS_status BIYOS_setvarstartsp(BIYOS_model *mdl,
                                 BIYOS_index n,
                                 const BIYOS_index *var,
                                 const BIYOS_real *start)
{
    return guarded<set_starts<List>>(mdl, Family::Variable, List{n, var}, start);
}

BIYOS_status BIYOS_setvarstartrg(BIYOS_model *mdl,
                                 BIYOS_index beg,
                                 BIYOS_index end,
                                 const BIYOS_real *start)
{
    return guarded<set_starts<Range>>(mdl, Family::Variable, Range{beg, end}, start);
}

BIYOS_status BIYOS_getvarstartsp(const BIYOS_model *mdl,
                                 BIYOS_index n,
                                 const BIYOS_index *var,
                                 BIYOS_real *start)
{
    return guarded<get_starts<List>>(mdl, Family::Variable, List{n, var}, start);
}

BIYOS_status BIYOS_getvarstartrg(const BIYOS_model *mdl,
                                 BIYOS_index beg,
                                 BIYOS_index end,
                                 BIYOS_real *start)
{
    return guarded<get_starts<Range>>(mdl, Family::Variable, Range{beg, end}, start);
}

BIYOS_status BIYOS_delvarstartsp(BIYOS_model *mdl, BIYOS_index n, const BIYOS_index *var)
{
    return guarded<delete_starts<List>>(mdl, Family::Variable, List{n, var});
}

BIYOS_status BIYOS_delvarstartrg(BIYOS_model *mdl, BIYOS_index beg, BIYOS_index end)
{
    return guarded<delete_starts<Range>>(mdl, Family::Variable, Range{beg, end});
}

BIYOS_status BIYOS_setvarmulstartsp(BIYOS_model *mdl,
                                    BIYOS_index n,
                                    const BIYOS_index *var,
                                    const BIYOS_real *mulstart)
{
    return guarded<set_multiplier_starts<List>>(mdl, Family::Variable, List{n, var}, mulstart);
}

BIYOS_status BIYOS_setvarmulstartrg(BIYOS_model *mdl,
                                    BIYOS_index beg,
                                    BIYOS_index end,
                                    const BIYOS_real *mulstart)
{
    const Range range{beg, end};
    return guarded<set_multiplier_starts<Range>>(mdl, Family::Variable, range, mulstart);
}

BIYOS_status BIYOS_getvarmulstartsp(const BIYOS_model *mdl,
                                    BIYOS_index n,
                                    const BIYOS_index *var,
                                    BIYOS_real *mulstart)
{
    return guarded<get_multiplier_starts<List>>(mdl, Family::Variable, List{n, var}, mulstart);
}

BIYOS_status BIYOS_getvarmulstartrg(const BIYOS_model *mdl,
                                    BIYOS_index beg,
                                    BIYOS_index end,
                                    BIYOS_real *mulstart)
{
    const Range range{beg, end};
    return guarded<get_multiplier_starts<Range>>(mdl, Family::Variable, range, mulstart);
}

BIYOS_status BIYOS_delvarmulstartsp(BIYOS_model *mdl, BIYOS_index n, const BIYOS_index *var)
{
    return guarded<delete_multiplier_starts<List>>(mdl, Family::Variable, List{n, var});
}

BIYOS_status BIYOS_delvarmulstartrg(BIYOS_model *mdl, BIYOS_index beg, BIYOS_index end)
{
    return guarded<delete_multiplier_starts<Range>>(mdl, Family::Variable, Range{beg, end});
}

BIYOS_status BIYOS_setconmulstartsp(BIYOS_model *mdl,
                                    BIYOS_index n,
                                    const BIYOS_index *con,
                                    const BIYOS_real *mulstart)
{
    return guarded<set_multiplier_starts<List>>(mdl, Family::Constraint, List{n, con}, mulstart);
}

BIYOS_status BIYOS_setconmulstartrg(BIYOS_model *mdl,
                                    BIYOS_index beg,
                                    BIYOS_index end,
                                    const BIYOS_real *mulstart)
{
    const Range range{beg, end};
    return guarded<set_multiplier_starts<Range>>(mdl, Family::Constraint, range, mulstart);
}

BIYOS_status BIYOS_getconmulstartsp(const BIYOS_model *mdl,
                                    BIYOS_index n,
                                    const BIYOS_index *con,
                                    BIYOS_real *mulstart)
{
    return guarded<get_multiplier_starts<List>>(mdl, Family::Constraint, List{n, con}, mulstart);
}

BIYOS_status BIYOS_getconmulstartrg(const BIYOS_model *mdl,
                                    BIYOS_index beg,
                                    BIYOS_index end,
                                    BIYOS_real *mulstart)
{
    const Range range{beg, end};
    return guarded<get_multiplier_starts<Range>>(mdl, Family::Constraint, range, mulstart);
}

BIYOS_status BIYOS_delconmulstartsp(BIYOS_model *mdl, BIYOS_index n, const BIYOS_index *con)
{
    return guarded<delete_multiplier_starts<List>>(mdl, Family::Constraint, List{n, con});
}

BIYOS_status BIYOS_delconmulstartrg(BIYOS_model *mdl, BIYOS_index beg, BIYOS_index end)
{
    return guarded<delete_multiplier_starts<Range>>(mdl, Family::Constraint, Range{beg, end});
}
