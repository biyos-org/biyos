#pragma once

#include "core/numbers.hpp"
#include "core/numeric/tolerances.hpp"
#include "core/options/lookup.hpp"
#include "ipm/form/pair.hpp"
#include "model/evaluation/evaluation.hpp"
#include "model/model.hpp"

#include <span>
#include <vector>

namespace biyos::solver::mpcc
{

struct Unit
{
    Index row = 0;
    Real coefficient = 0.0;
};

struct Column
{
    Real lower = 0.0;
    Real upper = 0.0;
    Band own;
    Unit unit;
};

struct Row
{
    Index function = 0;
    Real lower = 0.0;
    Real upper = 0.0;
    Band own;
};

enum class Carrier
{
    Row,
    Variable,
};

struct Holder
{
    Carrier carrier = Carrier::Row;
    Index index = 0;
};

struct Link
{
    Index record = 0;
    Holder a;
    Index b = 0;
};

struct Prefix
{
    Index variables = 0;
    Index rows = 0;
};

struct Lift
{
    Prefix prefix;
    std::vector<Column> columns;
    std::vector<Row> rows;
    std::vector<ipm::Pair> pairs;
    std::vector<Link> links;
    std::vector<Real> start;
};

Lift lift(const Model &model,
          Evaluation &evaluation,
          const Lookup &lookup,
          std::span<const Real> start);

}
