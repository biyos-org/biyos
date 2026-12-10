#pragma once

#include "handles.hpp"

#include <biyos/biyos.h>

#include <string>

namespace biyos::cli
{

Model read_model(BIYOS_env *env, const std::string &path, BIYOS_int format);

}
