#pragma once

#include "biyos/biyos.h"
#include "core/numbers.hpp"
#include "linalg/factor/factor.hpp"

namespace biyos::capi
{

void read_report(const BIYOS_factorrep &rep, Index size, linalg::Report &report);

}
