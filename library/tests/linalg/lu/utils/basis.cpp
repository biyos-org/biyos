#include "basis.hpp"

#include <cmath>
#include <utility>

namespace biyos::test
{

namespace
{

constexpr Real kOffDiagonal = 0.25;

Column random_column(Engine &engine, Index size, Index diagonal, Index extras)
{
    Column column{Term{.row = diagonal, .value = pivot(engine)}};
    std::vector<bool> used(to_size(size), false);
    used[to_size(diagonal)] = true;
    for (Index k = 0; k < extras && to_index(column.size()) < size; ++k)
    {
        const Index row = below(engine, size);
        if (!used[to_size(row)])
        {
            used[to_size(row)] = true;
            column.push_back(Term{.row = row, .value = kOffDiagonal * dyadic(engine)});
        }
    }
    return column;
}

std::vector<int> exponents(Engine &engine, Index size, Index spread)
{
    std::vector<int> result(to_size(size), 0);
    for (int &exponent : result)
    {
        exponent = spread == 0 ? 0 : below(engine, 2 * spread + 1) - spread;
    }
    return result;
}

}

Basis basis_of(Index height, const std::vector<Column> &columns, std::vector<Index> chosen)
{
    std::vector<Offset> starts{0};
    std::vector<Index> rows;
    std::vector<Real> values;
    for (const Column &column : columns)
    {
        for (const Term term : column)
        {
            rows.push_back(term.row);
            values.push_back(term.value);
        }
        starts.push_back(to_offset(rows.size()));
    }
    return Basis{.columns = linalg::Columns(height, std::move(starts), std::move(rows)),
                 .values = std::move(values),
                 .chosen = std::move(chosen)};
}

Basis random_basis(Engine &engine, Draw draw)
{
    const std::vector<Index> diagonal = shuffled(engine, draw.size);
    const std::vector<int> row_scales = exponents(engine, draw.size, draw.spread);
    const std::vector<int> column_scales = exponents(engine, draw.size, draw.spread);
    std::vector<Column> columns;
    for (Index j = 0; j < draw.size; ++j)
    {
        Column column = random_column(engine, draw.size, diagonal[to_size(j)], draw.extras);
        for (Term &term : column)
        {
            const int exponent = row_scales[to_size(term.row)] + column_scales[to_size(j)];
            term.value = std::ldexp(term.value, exponent);
        }
        columns.push_back(std::move(column));
    }
    return basis_of(draw.size, columns, shuffled(engine, draw.size));
}

Basis repaired(Basis basis, const linalg::Deficiency &deficiency)
{
    const Index width = basis.columns.width();
    for (std::size_t k = 0; k < deficiency.rejected.size(); ++k)
    {
        basis.chosen[to_size(deficiency.rejected[k])] = width + deficiency.unpivoted[k];
    }
    return basis;
}

Dense dense_of(const Basis &basis)
{
    const Index size = basis.columns.height();
    const Index width = basis.columns.width();
    const Real logical = linalg::value_of(basis.logical);
    Dense matrix = zeros(size);
    for (Index t = 0; t < size; ++t)
    {
        const Index j = basis.chosen[to_size(t)];
        if (j >= width)
        {
            matrix.at(j - width, t) = logical;
            continue;
        }
        const Offset first = basis.columns.starts()[to_size(j)];
        const std::span<const Index> rows = basis.columns.column(j);
        for (std::size_t k = 0; k < rows.size(); ++k)
        {
            matrix.at(rows[k], t) += basis.values[to_size(first) + k];
        }
    }
    return matrix;
}

std::vector<Real> random_vector(Engine &engine, Index size)
{
    std::vector<Real> result(to_size(size));
    for (Real &entry : result)
    {
        entry = dyadic(engine);
    }
    return result;
}

}
