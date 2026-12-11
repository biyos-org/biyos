#pragma once

#include "biyos/biyos.h"
#include "core/env/env.hpp"

namespace biyos::capi
{

void read_solver(Env &core, BIYOS_env *env, const char *name, BIYOS_ldl *table, void **data);

}
