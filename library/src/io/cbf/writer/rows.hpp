#pragma once

#include "core/numbers.hpp"
#include "io/cbf/writer/columns.hpp"
#include "model/model.hpp"

#include <vector>

namespace biyos::cbf
{

struct Row
{
    Index function;
    Index variable;
    Real constant;
};

struct Rows
{
    std::vector<Run> runs;
    std::vector<Row> rows;
};

Rows rows_of(const Model &model, const Columns &columns);

}
