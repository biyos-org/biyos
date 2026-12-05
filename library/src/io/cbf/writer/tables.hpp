#pragma once

#include "core/numbers.hpp"
#include "io/cbf/writer/columns.hpp"
#include "model/model.hpp"

#include <span>
#include <vector>

namespace biyos::cbf
{

using Table = std::vector<Real>;

struct Tables
{
    std::vector<Table> powers;
    std::vector<Table> duals;
};

void assign_tables(const Model &model, std::span<Run> runs, Tables &tables);

}
