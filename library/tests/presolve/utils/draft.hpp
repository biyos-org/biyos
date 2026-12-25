#pragma once

#include "core/numbers.hpp"
#include "draws.hpp"
#include "lines.hpp"
#include "model/model.hpp"
#include "presolve/matrix.hpp"
#include "program.hpp"
#include "sides.hpp"

#include <vector>

namespace biyos::test
{

struct Draft
{
    std::vector<Variable> columns;
    std::vector<Line> lines;
    std::vector<Real> costs;
    std::vector<Real> point;
};

Draft random_draft(Engine &engine);
Sides node_of(Engine &engine, const Draft &draft, const presolve::Matrix &matrix);
Program given(const Draft &draft, const presolve::Matrix &matrix, const Sides &used);
Program presolved(const Draft &draft, const presolve::Matrix &matrix, const Sides &used);

}
