#pragma once

#include "biyos/biyos.h"
#include "core/env/env.hpp"

#include <memory>

namespace biyos::test
{

BIYOS_ldl wrapped_table();
std::unique_ptr<biyos::Env> factor_env();

}
