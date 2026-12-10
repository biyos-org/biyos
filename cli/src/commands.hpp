#pragma once

#include "arguments.hpp"

#include <biyos/biyos.h>

namespace biyos::cli
{

void convert(BIYOS_env *env, const Arguments &args);
void version(BIYOS_env *env, const Arguments &args);

}
