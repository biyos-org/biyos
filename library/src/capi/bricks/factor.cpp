#include "biyos/biyos.h"

#include "capi/bricks/bricks.hpp"
#include "capi/bricks/reader.hpp"
#include "capi/bricks/solver.hpp"
#include "capi/utils/entry.hpp"
#include "linalg/factor/factor.hpp"

using biyos::capi::add_brick;
using biyos::capi::guarded;
using biyos::capi::read_solver;
using biyos::capi::remove_brick;
using biyos::capi::UserSolver;
using biyos::linalg::LinearSolver;

BIYOS_status BIYOS_addenvldl(BIYOS_env *env, const char *name, const BIYOS_ldl *table, void *data)
{
    return guarded<add_brick<UserSolver>>(env, name, table, data);
}

BIYOS_status BIYOS_delenvldl(BIYOS_env *env, const char *name)
{
    return guarded<remove_brick<LinearSolver>>(env, name);
}

BIYOS_status BIYOS_getenvldl(BIYOS_env *env, const char *name, BIYOS_ldl *table, void **data)
{
    return guarded<read_solver>(env, env, name, table, data);
}
