#pragma once

#include "core/numbers.hpp"
#include "expr/forms/terms.hpp"
#include "io/cbf/domains.hpp"
#include "model/model.hpp"

#include <cstddef>
#include <string>
#include <vector>

namespace biyos::cbf
{

struct Block
{
    Domain domain;
    Index size;
    std::size_t line;
};

struct Entry
{
    Index row;
    Index column;
    Real value;
    std::size_t line;
};

struct Matrix
{
    Index order;
    Index first;
    std::size_t line;
};

struct Instance
{
    std::vector<std::vector<Real>> powers;
    std::vector<std::vector<Real>> duals;
    ObjectiveSense sense = ObjectiveSense::Minimize;
    std::vector<Variable> variables;
    std::vector<Block> columns;
    std::vector<Block> rows;
    std::vector<Real> constants;
    std::vector<LinearTerm> objective;
    Real constant = 0.0;
    std::vector<Entry> entries;
    std::vector<Matrix> matrix_variables;
    std::vector<Matrix> matrix_constraints;
    std::vector<Entry> matrix_entries;
    std::vector<Real> matrix_constants;
};

Model model_of(Instance &instance, const std::string &file);

}
