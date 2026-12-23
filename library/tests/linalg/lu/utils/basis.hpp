#pragma once

#include "core/numbers.hpp"
#include "dense.hpp"
#include "draws.hpp"
#include "linalg/lu/factors.hpp"
#include "linalg/lu/source.hpp"
#include "linalg/sparse/columns.hpp"

#include <vector>

namespace biyos::test
{

struct Term
{
    Index row;
    Real value;
};

using Column = std::vector<Term>;

struct Basis
{
    linalg::Columns columns;
    std::vector<Real> values;
    std::vector<Index> chosen;
    linalg::Logical logical = linalg::Logical::Unit;

    linalg::Source source() const
    {
        return linalg::Source{.columns = columns, .values = values, .logical = logical};
    }
};

struct Draw
{
    Index size;
    Index extras;
    Index spread;
};

Basis basis_of(Index height, const std::vector<Column> &columns, std::vector<Index> chosen);
Basis random_basis(Engine &engine, Draw draw);
Basis repaired(Basis basis, const linalg::Deficiency &deficiency);
Dense dense_of(const Basis &basis);
std::vector<Real> random_vector(Engine &engine, Index size);

}
