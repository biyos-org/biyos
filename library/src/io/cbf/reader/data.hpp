#pragma once

#include "io/cbf/reader/body.hpp"
#include "io/cbf/reader/instance.hpp"

namespace biyos::cbf
{

void read_objective_terms(Body &body, Instance &instance);
void read_objective_constant(Body &body, Instance &instance);
void read_terms(Body &body, Instance &instance);
void read_constants(Body &body, Instance &instance);

}
