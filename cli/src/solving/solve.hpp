#pragma once

#include "handles.hpp"

#include <biyos/biyos.h>

#include <string>

namespace biyos::cli
{

Result solved(BIYOS_env *env, BIYOS_model *mdl);
void solve_model(BIYOS_env *env, BIYOS_model *mdl, const std::string &output);

}
