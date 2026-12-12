#pragma once

#include <biyos/biyos.h>

#include <string_view>

namespace bench
{

void set_option(BIYOS_env *env, std::string_view argument);

}
