#pragma once

#include "biyos/biyos.h"
#include "core/numbers.hpp"
#include "linalg/factor/factor.hpp"

namespace biyos::capi
{

void read_report(const BIYOS_ldlrep &rep, Index size, linalg::Report &report);
void check_size(const BIYOS_ldlrep &rep);
void write_report(const linalg::Report &report, BIYOS_ldlrep &rep);

}
