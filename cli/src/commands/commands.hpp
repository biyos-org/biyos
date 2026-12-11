#pragma once

#include "arguments.hpp"

#include <biyos/biyos.h>

namespace biyos::cli
{

void ampl(BIYOS_env *env, const Arguments &args);
void check(BIYOS_env *env, const Arguments &args);
void convert(BIYOS_env *env, const Arguments &args);
void replay(BIYOS_env *env, const Arguments &args);
void solve(BIYOS_env *env, const Arguments &args);
void version(BIYOS_env *env, const Arguments &args);

}
