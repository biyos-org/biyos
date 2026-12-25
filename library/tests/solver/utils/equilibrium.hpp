#pragma once

#include "core/numbers.hpp"
#include "core/numeric/limits.hpp"
#include "expr/forms/terms.hpp"
#include "model/model.hpp"

#include <vector>

namespace biyos::test
{

struct Polynomial
{
    Real constant = 0.0;
    std::vector<LinearTerm> linear{};
    std::vector<QuadraticTerm> quadratic{};
};

struct Row
{
    Polynomial function{};
    Real lower = 0.0;
    Real upper = kInfinity;
};

struct Relation
{
    Polynomial function{};
    Real lower = 0.0;
    Real upper = kInfinity;
    Polynomial multiplier{};
};

struct Equilibrium
{
    std::vector<Variable> variables{};
    Polynomial objective{};
    ObjectiveSense sense = ObjectiveSense::Minimize;
    std::vector<Row> rows{};
    std::vector<Relation> relations{};
};

Index add_function(Model &model, const Polynomial &polynomial);
void add_row(Model &model, const Row &row);
Polynomial variable(Index index);
Polynomial distance(const std::vector<Real> &target);
Model model_of(const Equilibrium &problem);

}
