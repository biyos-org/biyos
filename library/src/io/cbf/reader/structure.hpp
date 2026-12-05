#pragma once

#include "io/cbf/reader/body.hpp"
#include "io/cbf/reader/instance.hpp"
#include "model/model.hpp"

#include <vector>

namespace biyos::cbf
{

void read_version(Body &body);
void read_tables(Body &body, std::vector<std::vector<Real>> &tables);
ObjectiveSense read_sense(Body &body);
void read_variables(Body &body, Instance &instance);
void read_integers(Body &body, Instance &instance);
void read_constraints(Body &body, Instance &instance);

}
