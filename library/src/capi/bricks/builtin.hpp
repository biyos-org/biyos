#pragma once

#include "biyos/biyos.h"

#include <string>
#include <vector>

namespace biyos::capi
{

struct Builtin
{
    BIYOS_env *env;
    std::string name;
};

BIYOS_ldl builtin_table() noexcept;
std::vector<Builtin> builtins_of(BIYOS_env *env);

}
